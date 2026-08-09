#include "session_orchestrator.hpp"

#include "protocol/catalog_protocol.hpp"
#include "protocol/raw_catalog_enums.hpp"

#include <algorithm>
#include <new>
#include <string_view>
#include <utility>

namespace dusk::ra::core {
namespace {

constexpr std::uint32_t kGameId = 3934;
constexpr std::string_view kGameHash = "0d02d0c796d09d6df9109ffba0dca877";

bool valid_transport_result(CatalogTransportResult result) noexcept {
  return result == CatalogTransportResult::Response ||
         result == CatalogTransportResult::Unavailable ||
         result == CatalogTransportResult::Timeout ||
         result == CatalogTransportResult::Canceled ||
         result == CatalogTransportResult::Failed;
}

bool fallback_statuses_match(const std::vector<MappingDefinitionStatus>& statuses) noexcept {
  return std::all_of(statuses.begin(), statuses.end(), [](MappingDefinitionStatus status) {
    return status == MappingDefinitionStatus::Matched;
  });
}

bool blocks_fresh_catalog(const std::vector<MappingDefinitionStatus>& statuses) noexcept {
  return std::any_of(statuses.begin(), statuses.end(), [](MappingDefinitionStatus status) {
    return status == MappingDefinitionStatus::DuplicateMapping ||
           status == MappingDefinitionStatus::NonCore;
  });
}

}  // namespace

SessionOrchestrator::SessionOrchestrator(SessionCore& session, AccountState& account,
                                         CatalogState& catalog,
                                         std::vector<MappingDefinition> mappings)
    : creator_thread_(std::this_thread::get_id()),
      session_(session),
      account_(account),
      catalog_(catalog),
      mappings_(std::move(mappings)) {}

bool SessionOrchestrator::on_creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

bool SessionOrchestrator::valid_configuration(protocol::GameView game) const noexcept {
  return game.game_id == kGameId && game.game_hash == kGameHash && !mappings_.empty() &&
         mappings_.size() <= 4096;
}

void SessionOrchestrator::clear_locked() noexcept {
  completion_.reset();
  fetching_generation_.reset();
  fallback_statuses_.clear();
  mapping_statuses_.clear();
  catalog_source_ = CatalogSource::None;
  last_catalog_completion_ = {};
  fallback_eligible_ = false;
}

void SessionOrchestrator::stop_fetching_locked() noexcept {
  completion_.reset();
  fetching_generation_.reset();
  fallback_statuses_.clear();
  fallback_eligible_ = false;
}

OrchestratorBeginOutcome SessionOrchestrator::begin(protocol::GameView game) noexcept {
  try {
    if (!on_creator_thread()) return {OrchestratorBeginResult::InvalidState, std::nullopt};
    if (!valid_configuration(game))
      return {OrchestratorBeginResult::InvalidConfiguration, std::nullopt};
    if (session_.snapshot().state != SessionState::NeedsAuthentication)
      return {OrchestratorBeginResult::InvalidState, std::nullopt};

    const AccountStateResult account_load = account_.load();
    if (account_load == AccountStateResult::NotFound)
      return {OrchestratorBeginResult::NeedsAuthentication, std::nullopt};
    if (account_load != AccountStateResult::Ok)
      return {OrchestratorBeginResult::AccountUnavailable, std::nullopt};

    AccountView account;
    if (account_.view(&account) != AccountStateResult::Ok)
      return {OrchestratorBeginResult::AccountUnavailable, std::nullopt};

    protocol::CatalogRequest request;
    const protocol::CatalogAccountView catalog_account{
        std::string_view(reinterpret_cast<const char*>(account.username), account.username_size),
        std::string_view(reinterpret_cast<const char*>(account.token), account.token_size)};
    if (protocol::build_fetch_game_sets_request(catalog_account, request) !=
        protocol::CatalogProtocolResult::Ok)
      return {OrchestratorBeginResult::AccountUnavailable, std::nullopt};

    std::vector<MappingDefinitionStatus> candidate_statuses;
    bool fallback_eligible = false;
    if (catalog_.load() == CatalogStateResult::Ok) {
      CatalogView view;
      if (catalog_.view(&view) == CatalogStateResult::Ok &&
          gate_mapping_definitions(*view.snapshot, mappings_, candidate_statuses) ==
              MappingDefinitionGateResult::Ok &&
          fallback_statuses_match(candidate_statuses)) {
        fallback_eligible = true;
      }
    }

    if (!session_.begin_authentication() || !session_.authentication_accepted())
      return {OrchestratorBeginResult::InvalidState, std::nullopt};
    const SessionSnapshot session_snapshot = session_.snapshot();
    if (session_snapshot.state != SessionState::FetchingCatalog) {
      return {OrchestratorBeginResult::Blocked, std::nullopt};
    }

    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!accepting_) return {OrchestratorBeginResult::Blocked, std::nullopt};
      clear_locked();
      fetching_generation_ = session_snapshot.generation;
      fallback_eligible_ = fallback_eligible;
      if (fallback_eligible_) fallback_statuses_ = std::move(candidate_statuses);
    }
    return {OrchestratorBeginResult::RequestReady,
            CatalogEpoch{session_snapshot.generation, std::move(request)}};
  } catch (...) {
    if (session_.snapshot().state == SessionState::FetchingCatalog) block_catalog();
    return {OrchestratorBeginResult::Blocked, std::nullopt};
  }
}

bool SessionOrchestrator::post_catalog_completion(std::uint64_t generation,
                                                  CatalogTransportResult result, int http_status,
                                                  std::string_view body) noexcept {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!accepting_ || !fetching_generation_ || *fetching_generation_ != generation || completion_)
    return false;
  const SessionSnapshot snapshot = session_.snapshot();
  if (snapshot.state != SessionState::FetchingCatalog || snapshot.generation != generation)
    return false;

  Completion completion;
  completion.generation = generation;
  completion.result = result;
  completion.http_status = http_status;
  completion.malformed = !valid_transport_result(result) ||
                         ((result == CatalogTransportResult::Unavailable ||
                           result == CatalogTransportResult::Timeout ||
                           result == CatalogTransportResult::Canceled) &&
                          (http_status != 0 || !body.empty()));
  completion.oversized = body.size() > protocol::kMaxCatalogResponseBytes;
  if (!completion.oversized) {
    try {
      completion.body.assign(body.data(), body.size());
    } catch (...) {
      completion.malformed = true;
    }
  }
  completion_ = std::move(completion);
  last_catalog_completion_ = {
      result, http_status, body.size(), protocol::CatalogProtocolResult::InvalidResponse, true};
  return true;
}

void SessionOrchestrator::block_catalog() noexcept {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stop_fetching_locked();
    mapping_statuses_.clear();
    catalog_source_ = CatalogSource::None;
  }
  session_.block_catalog();
}

OrchestratorPumpOutcome SessionOrchestrator::process_catalog_completion(
    Completion completion) noexcept {
  if (completion.malformed || completion.oversized ||
      completion.result == CatalogTransportResult::Canceled) {
    block_catalog();
    return {OrchestratorPumpResult::Blocked, std::nullopt};
  }

  if (completion.result == CatalogTransportResult::Unavailable ||
      completion.result == CatalogTransportResult::Timeout) {
    bool fallback_eligible = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      fallback_eligible = fallback_eligible_;
    }
    if (!fallback_eligible || !session_.activate_offline_catalog()) {
      block_catalog();
      return {OrchestratorPumpResult::Blocked, std::nullopt};
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      mapping_statuses_ = std::move(fallback_statuses_);
      catalog_source_ = CatalogSource::Fallback;
      stop_fetching_locked();
    }
    return {OrchestratorPumpResult::OfflineFallback, std::nullopt};
  }

  CatalogSnapshot fresh;
  const auto parse_result = protocol::parse_fetch_game_sets_response(
      completion.http_status, completion.body, fresh);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    last_catalog_completion_.parse_result = parse_result;
  }
  if (completion.result != CatalogTransportResult::Response ||
      parse_result != protocol::CatalogProtocolResult::Ok) {
    block_catalog();
    return {OrchestratorPumpResult::Blocked, std::nullopt};
  }

  std::vector<MappingDefinitionStatus> statuses;
  if (gate_mapping_definitions(fresh, mappings_, statuses) != MappingDefinitionGateResult::Ok ||
      blocks_fresh_catalog(statuses) || catalog_.store(fresh) != CatalogStateResult::Ok) {
    block_catalog();
    return {OrchestratorPumpResult::Blocked, std::nullopt};
  }

  if (account_.load() != AccountStateResult::Ok) {
    block_catalog();
    return {OrchestratorPumpResult::Blocked, std::nullopt};
  }
  AccountView account;
  if (account_.view(&account) != AccountStateResult::Ok) {
    block_catalog();
    return {OrchestratorPumpResult::Blocked, std::nullopt};
  }
  const protocol::AccountView start_account{
      std::string_view(reinterpret_cast<const char*>(account.username), account.username_size),
      std::string_view(reinterpret_cast<const char*>(account.token), account.token_size)};
  const protocol::GameView game{kGameId, kGameHash};
  std::optional<StartSessionEpoch> start_session = session_.begin_start_session(start_account, game);
  if (!start_session) {
    block_catalog();
    return {OrchestratorPumpResult::Blocked, std::nullopt};
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    mapping_statuses_ = std::move(statuses);
    catalog_source_ = CatalogSource::Fresh;
    stop_fetching_locked();
  }
  return {OrchestratorPumpResult::StartSessionReady, std::move(start_session)};
}

OrchestratorPumpOutcome SessionOrchestrator::pump() noexcept {
  if (!on_creator_thread()) return {OrchestratorPumpResult::Idle, std::nullopt};

  if (session_.pump()) {
    return {session_.snapshot().state == SessionState::Blocked ? OrchestratorPumpResult::Blocked
                                                                 : OrchestratorPumpResult::SessionAdvanced,
            std::nullopt};
  }

  std::optional<Completion> completion;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!completion_) return {OrchestratorPumpResult::Idle, std::nullopt};
    const SessionSnapshot snapshot = session_.snapshot();
    if (!fetching_generation_ || completion_->generation != *fetching_generation_ ||
        snapshot.state != SessionState::FetchingCatalog ||
        snapshot.generation != completion_->generation) {
      clear_locked();
      return {OrchestratorPumpResult::Idle, std::nullopt};
    }
    completion = std::move(completion_);
  }
  return process_catalog_completion(std::move(*completion));
}

bool SessionOrchestrator::invalidate() noexcept {
  if (!on_creator_thread()) return false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    clear_locked();
  }
  return session_.invalidate();
}

bool SessionOrchestrator::shutdown() noexcept {
  if (!on_creator_thread()) return false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    accepting_ = false;
    clear_locked();
  }
  return session_.shutdown();
}

SessionOrchestratorSnapshot SessionOrchestrator::snapshot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {catalog_source_, mapping_statuses_};
}

CatalogCompletionInfo SessionOrchestrator::last_catalog_completion() const noexcept {
  std::lock_guard<std::mutex> lock(mutex_);
  return last_catalog_completion_;
}

}  // namespace dusk::ra::core
