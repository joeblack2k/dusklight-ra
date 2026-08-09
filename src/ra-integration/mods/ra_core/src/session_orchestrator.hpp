#pragma once

#include "account_state.hpp"
#include "catalog_state.hpp"
#include "mapping_definition_gate.hpp"
#include "protocol/catalog_protocol.hpp"
#include "session_core.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace dusk::ra::core {

enum class CatalogTransportResult {
  Response,
  Unavailable,
  Timeout,
  Canceled,
  Failed,
};

enum class CatalogSource {
  None,
  Fresh,
  Fallback,
};

enum class OrchestratorBeginResult {
  RequestReady,
  NeedsAuthentication,
  AccountUnavailable,
  InvalidConfiguration,
  InvalidState,
  Blocked,
};

enum class OrchestratorPumpResult {
  Idle,
  StartSessionReady,
  OfflineFallback,
  SessionAdvanced,
  Blocked,
};

struct CatalogEpoch {
  std::uint64_t generation = 0;
  protocol::CatalogRequest request;
  CatalogEpoch() = default;
  CatalogEpoch(std::uint64_t generation_value, protocol::CatalogRequest request_value)
      : generation(generation_value), request(std::move(request_value)) {}
  CatalogEpoch(CatalogEpoch&&) noexcept = default;
  CatalogEpoch& operator=(CatalogEpoch&&) noexcept = default;
  CatalogEpoch(const CatalogEpoch&) = delete;
  CatalogEpoch& operator=(const CatalogEpoch&) = delete;
};

struct OrchestratorBeginOutcome {
  OrchestratorBeginResult result = OrchestratorBeginResult::InvalidState;
  std::optional<CatalogEpoch> catalog;
};

struct OrchestratorPumpOutcome {
  OrchestratorPumpResult result = OrchestratorPumpResult::Idle;
  std::optional<StartSessionEpoch> start_session;
};

struct SessionOrchestratorSnapshot {
  CatalogSource catalog_source = CatalogSource::None;
  std::vector<MappingDefinitionStatus> mapping_statuses;
};

struct CatalogCompletionInfo {
  CatalogTransportResult result = CatalogTransportResult::Canceled;
  int http_status = 0;
  std::size_t body_size = 0;
  protocol::CatalogProtocolResult parse_result = protocol::CatalogProtocolResult::InvalidResponse;
  bool present = false;
};

class SessionOrchestrator {
 public:
  SessionOrchestrator(SessionCore& session, AccountState& account, CatalogState& catalog,
                      std::vector<MappingDefinition> mappings);

  OrchestratorBeginOutcome begin(protocol::GameView game) noexcept;
  bool post_catalog_completion(std::uint64_t generation, CatalogTransportResult result,
                               int http_status, std::string_view body) noexcept;
  OrchestratorPumpOutcome pump() noexcept;
  bool invalidate() noexcept;
  bool shutdown() noexcept;
  SessionOrchestratorSnapshot snapshot() const;
  CatalogCompletionInfo last_catalog_completion() const noexcept;

 private:
  struct Completion {
    std::uint64_t generation = 0;
    CatalogTransportResult result = CatalogTransportResult::Canceled;
    int http_status = 0;
    std::string body;
    bool malformed = false;
    bool oversized = false;
  };

  bool on_creator_thread() const noexcept;
  bool valid_configuration(protocol::GameView game) const noexcept;
  void clear_locked() noexcept;
  void stop_fetching_locked() noexcept;
  void block_catalog() noexcept;
  OrchestratorPumpOutcome process_catalog_completion(Completion completion) noexcept;

  const std::thread::id creator_thread_;
  SessionCore& session_;
  AccountState& account_;
  CatalogState& catalog_;
  const std::vector<MappingDefinition> mappings_;
  mutable std::mutex mutex_;
  std::optional<Completion> completion_;
  std::optional<std::uint64_t> fetching_generation_;
  std::vector<MappingDefinitionStatus> fallback_statuses_;
  std::vector<MappingDefinitionStatus> mapping_statuses_;
  CatalogSource catalog_source_ = CatalogSource::None;
  CatalogCompletionInfo last_catalog_completion_;
  bool fallback_eligible_ = false;
  bool accepting_ = true;
};

}  // namespace dusk::ra::core
