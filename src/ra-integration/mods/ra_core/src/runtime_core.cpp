#include "runtime_core.hpp"

#include "logical_disc.hpp"
#include "sha256.hpp"

extern "C" {
#include "rc_consoles.h"
}

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <limits>
#include <new>
#include <system_error>
#include <utility>
#include <string_view>

namespace dusk::ra::core {
namespace {

constexpr std::uint32_t kForcedGameId = 3934;
constexpr char kForcedDiscId[] = "GZ2E01";
constexpr char kForcedGameHash[] = "0d02d0c796d09d6df9109ffba0dca877";

void wipe_secret(char* value, std::size_t size) noexcept {
  volatile char* target = value;
  while (size--) *target++ = '\0';
}

bool is_lower_hex_hash(const char* hash) {
  if (!hash) return false;
  for (std::size_t index = 0; index < 32; ++index) {
    const char value = hash[index];
    if (!((value >= '0' && value <= '9') || (value >= 'a' && value <= 'f'))) return false;
  }
  return hash[32] == '\0';
}

bool valid_revision(const char* value, std::string& copy) {
  if (!value) return false;
  std::size_t size = 0;
  while (size <= IntentStore::kMaxMappingRevision && value[size] != '\0') ++size;
  if (size == 0 || size > IntentStore::kMaxMappingRevision) return false;
  for (std::size_t i = 0; i < size; ++i) {
    const unsigned char c = static_cast<unsigned char>(value[i]);
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
          c == '-' || c == '_' || c == '.' || c == '+' || c == ':')) return false;
  }
  copy.assign(value, size);
  return true;
}

bool has_field(std::uint32_t size, std::size_t offset, std::size_t width) {
  return size >= offset && width <= size - offset;
}

bool same_identity(const IntentStoreIdentity& a, const IntentStoreIdentity& b) {
  return a.account_digest == b.account_digest && a.game_id == b.game_id &&
         a.game_hash == b.game_hash;
}

bool is_valid_disc_id(const char id[7]) {
  if (!id || id[6] != '\0') return false;
  for (std::size_t index = 0; index < 6; ++index) {
    const unsigned char value = static_cast<unsigned char>(id[index]);
    if (!((value >= '0' && value <= '9') || (value >= 'A' && value <= 'Z'))) return false;
  }
  return true;
}

bool is_terminal_for_disc(SessionState state) {
  switch (state) {
    case SessionState::Disabled:
    case SessionState::ShuttingDown: return true;
    case SessionState::WaitingForDisc:
    case SessionState::HashingDisc:
    case SessionState::UnsupportedDisc:
    case SessionState::NeedsAuthentication:
    case SessionState::Authenticating:
    case SessionState::FetchingCatalog:
    case SessionState::StartingSession:
    case SessionState::Active:
    case SessionState::OfflineActive:
    case SessionState::Blocked: return false;
  }
  return true;
}

void lifecycle_callback(ModContext* context, ModContext* subject, const char*,
                        ModLifecycleEvent event, void* user_data) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (runtime) runtime->on_lifecycle(context, subject, event);
}

class DiscAdapter {
 public:
  DiscAdapter(const DiscService* service, ModContext* context, std::uint64_t generation,
              std::uint64_t logical_size, std::atomic<bool>& cancelled)
      : service_(service),
        context_(context),
        generation_(generation),
        logical_size_(logical_size),
        cancelled_(cancelled) {}

  disc::LogicalDiscView view() { return {this, logical_size_, read_at}; }

  DiscResult result() const noexcept { return result_; }

 private:
  static bool read_at(void* context, std::uint64_t offset, std::uint8_t* out, std::size_t size) {
    auto* adapter = static_cast<DiscAdapter*>(context);
    if (!adapter || adapter->cancelled_.load(std::memory_order_acquire)) {
      if (adapter) adapter->record(DISC_UNAVAILABLE);
      return false;
    }
    const DiscResult result =
        adapter->service_->read_at(adapter->context_, adapter->generation_, offset, out, size);
    if (result != DISC_OK) {
      adapter->record(result);
      return false;
    }
    return true;
  }

  void record(DiscResult result) noexcept {
    if (result_ == DISC_OK) result_ = result;
  }

  const DiscService* const service_;
  ModContext* const context_;
  const std::uint64_t generation_;
  const std::uint64_t logical_size_;
  std::atomic<bool>& cancelled_;
  DiscResult result_ = DISC_OK;
};

}  // namespace

RuntimeCore::RuntimeCore(const HostService* host, const DiscService* disc, const HttpService* http,
                         const PersistentStorageService* persistent,
                         const SecretStorageService* secret, ModContext* core_context,
                         const UiService* ui, const LogService* log)
    : creator_thread_(std::this_thread::get_id()),
      host_(host),
      disc_(disc),
      http_(http),
      persistent_(persistent),
      secret_(secret),
      core_context_(core_context),
      ui_(ui),
      log_(log) {}

RuntimeCore::~RuntimeCore() {
  cancelled_.store(true, std::memory_order_release);
  {
    std::lock_guard<std::mutex> lock(completion_mutex_);
    accepting_posts_ = false;
    completion_.reset();
  }
  invalidate_login();
  if (worker_.joinable()) worker_.join();
}

bool RuntimeCore::on_creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

bool RuntimeCore::valid_runtime_services() const noexcept {
  constexpr std::size_t required_size =
      offsetof(HostService, unwatch_mod_lifecycle) + sizeof(HostService::unwatch_mod_lifecycle);
  return core_context_ && host_ && host_->header.struct_size >= required_size &&
         host_->header.major_version == HOST_SERVICE_MAJOR &&
         host_->header.minor_version >= 0 &&
         host_->mod_id && host_->mod_version && host_->watch_mod_lifecycle &&
         host_->unwatch_mod_lifecycle;
}

bool RuntimeCore::valid_http_service() const noexcept {
  constexpr std::size_t required_size =
      offsetof(HttpService, cancel) + sizeof(HttpService::cancel);
  return http_ && http_->header.struct_size >= required_size &&
         http_->header.major_version == HTTP_SERVICE_MAJOR &&
         http_->header.minor_version >= HTTP_SERVICE_MINOR && http_->begin && http_->cancel;
}

bool RuntimeCore::valid_persistent_service(const PersistentStorageService* service) const noexcept {
  constexpr std::size_t required_size =
      offsetof(PersistentStorageService, remove) + sizeof(PersistentStorageService::remove);
  return service && service->header.struct_size >= required_size &&
         service->header.major_version == PERSISTENT_STORAGE_SERVICE_MAJOR &&
         service->header.minor_version >= PERSISTENT_STORAGE_SERVICE_MINOR && service->read &&
         service->free && service->write && service->remove;
}

bool RuntimeCore::valid_secret_service(const SecretStorageService* service) const noexcept {
  constexpr std::size_t required_size =
      offsetof(SecretStorageService, remove) + sizeof(SecretStorageService::remove);
  return service && service->header.struct_size >= required_size &&
         service->header.major_version == SECRET_STORAGE_SERVICE_MAJOR &&
         service->header.minor_version >= SECRET_STORAGE_SERVICE_MINOR && service->get &&
         service->free && service->put && service->remove;
}

bool RuntimeCore::valid_ui_service() const noexcept {
  constexpr std::size_t required_size =
      offsetof(UiService, elem_set_text) + sizeof(UiService::elem_set_text);
  return ui_ && ui_->header.struct_size >= required_size &&
         ui_->header.major_version == UI_SERVICE_MAJOR &&
         ui_->register_mods_panel && ui_->pane_add_text && ui_->pane_add_control &&
         ui_->elem_set_text;
}

bool RuntimeCore::valid_ui_context(ModContext* context) const noexcept {
  return on_creator_thread() && context == core_context_ && initialized_ && valid_ui_service();
}

ModResult RuntimeCore::initialize() {
  if (!on_creator_thread()) return MOD_UNAVAILABLE;
  if (initialized_ || !valid_runtime_services() || (ui_ && !valid_ui_service()))
    return MOD_UNAVAILABLE;
  if (!session_.enable()) return MOD_ERROR;

  try {
    const bool need_fallback_storage =
        !valid_persistent_service(persistent_) ||
#if defined(__ANDROID__) || defined(RA_CORE_HASH_TEST_MODE)
        !valid_secret_service(secret_);
#else
        true;
#endif
    if (need_fallback_storage)
      fallback_storage_ = std::make_unique<FileStorage>(host_, core_context_);
    persistent_storage_ = valid_persistent_service(persistent_)
                              ? persistent_
                              : (fallback_storage_ && fallback_storage_->ready()
                                     ? fallback_storage_->persistent_service()
                                     : nullptr);
    secret_storage_ =
#if defined(__ANDROID__) || defined(RA_CORE_HASH_TEST_MODE)
        valid_secret_service(secret_)
            ? secret_
            : (fallback_storage_ && fallback_storage_->ready()
                   ? fallback_storage_->secret_service()
                   : nullptr);
#else
        fallback_storage_ && fallback_storage_->ready()
            ? fallback_storage_->secret_service()
            : (valid_secret_service(secret_) ? secret_ : nullptr);
#endif
  } catch (...) {
    fallback_storage_.reset();
    persistent_storage_ = nullptr;
    secret_storage_ = nullptr;
  }

  std::uint64_t watcher = 0;
  if (host_->watch_mod_lifecycle(core_context_, lifecycle_callback, this, &watcher) != MOD_OK ||
      watcher == 0) {
    session_.shutdown();
    return MOD_UNAVAILABLE;
  }

  lifecycle_handle_ = watcher;
  try {
    if (valid_http_service()) {
      login_transport_ = std::make_unique<LoginTransport>(*this, core_context_, *http_);
      if (!login_transport_->ready()) throw std::bad_alloc();
    }
  } catch (...) {
    initialized_ = false;
    host_->unwatch_mod_lifecycle(core_context_, lifecycle_handle_);
    lifecycle_handle_ = 0;
    session_.shutdown();
    return MOD_UNAVAILABLE;
  }
  initialized_ = true;
  if (ui_ && !register_login_panel()) {
    initialized_ = false;
    host_->unwatch_mod_lifecycle(core_context_, lifecycle_handle_);
    lifecycle_handle_ = 0;
    session_.shutdown();
    return MOD_UNAVAILABLE;
  }
  {
    std::lock_guard<std::mutex> lock(completion_mutex_);
    accepting_posts_ = true;
  }
  return MOD_OK;
}

bool RuntimeCore::valid_descriptor(const RaProviderDesc& descriptor) const noexcept {
  if (descriptor.struct_size < RA_PROVIDER_DESC_V1_SIZE || descriptor.game_id != kForcedGameId ||
      !descriptor.mappings || descriptor.mapping_count == 0 || descriptor.mapping_count > 4096 ||
      descriptor.allowed_hash_count > 16 ||
      (descriptor.allowed_hash_count != 0 && !descriptor.allowed_hashes))
    return false;
  if (descriptor.console_id == 0) return false;
  if (descriptor.console_id != RC_CONSOLE_GAMECUBE) return false;
  for (std::size_t index = 0; index < descriptor.allowed_hash_count; ++index) {
    if (!is_lower_hex_hash(descriptor.allowed_hashes[index])) return false;
  }
  for (std::size_t index = 0; index < descriptor.mapping_count; ++index)
    if (descriptor.mappings[index].struct_size < RA_MAPPING_DEFINITION_V1_SIZE ||
        descriptor.mappings[index].achievement_id == 0)
      return false;
  return true;
}

bool RuntimeCore::increment_provider_generation() {
  if (provider_generation_ == std::numeric_limits<std::uint64_t>::max()) return false;
  ++provider_generation_;
  return true;
}

bool RuntimeCore::invalidate_session() {
  if (!session_.invalidate()) {
    force_blocked();
    return false;
  }
  return true;
}

void RuntimeCore::cancel_worker() {
  cancelled_.store(true, std::memory_order_release);
}

void RuntimeCore::join_completed_worker() {
  if (worker_.joinable() && worker_completed_.load(std::memory_order_acquire)) {
    worker_.join();
    worker_completed_.store(false, std::memory_order_release);
  }
}

void RuntimeCore::clear_presented_disc() {
  intents_ready_generation_.reset();
  award_scheduler_.reset();
  ping_scheduler_.reset();
  intent_store_.reset();
  intent_identity_.reset();
  frame_counter_ = 0;
  disc_generation_ = 0;
  logical_size_ = 0;
  std::memset(disc_id_, 0, sizeof(disc_id_));
  std::memset(game_hash_, 0, sizeof(game_hash_));
}

void RuntimeCore::invalidate_transports() noexcept {
  if (award_scheduler_) award_scheduler_->invalidate();
  if (ping_scheduler_) ping_scheduler_->invalidate();
  if (catalog_transport_) catalog_transport_->invalidate();
  if (start_transport_) start_transport_->invalidate();
}

bool RuntimeCore::clear_provider(bool shutdown_orchestrator) {
  invalidate_login();
  invalidate_transports();
  bool result = true;
  if (orchestrator_) {
    result = shutdown_orchestrator ? orchestrator_->shutdown() : orchestrator_->invalidate();
  } else {
    result = shutdown_orchestrator ? session_.shutdown() : session_.invalidate();
  }
  start_transport_.reset();
  catalog_transport_.reset();
  orchestrator_.reset();
  if (catalog_) catalog_->shutdown();
  if (account_) account_->shutdown();
  catalog_.reset();
  account_.reset();
  provider_.reset();
  clear_presented_disc();
  return result;
}

void RuntimeCore::invalidate_login() noexcept {
  if (login_generation_ != std::numeric_limits<std::uint64_t>::max()) ++login_generation_;
  login_in_flight_ = false;
  wipe_secret(login_password_, sizeof(login_password_));
  if (login_transport_) login_transport_->invalidate();
  std::lock_guard<std::mutex> lock(completion_mutex_);
  login_completion_.reset();
  accepted_login_generation_ = 0;
}

void RuntimeCore::post_login_completion(LoginTransportCompletion completion) noexcept {
  std::lock_guard<std::mutex> lock(completion_mutex_);
  if (accepting_posts_ && !login_completion_ && accepted_login_generation_ != 0 &&
      completion.generation == accepted_login_generation_)
    login_completion_ = std::move(completion);
}

void RuntimeCore::set_login_status(const char* status) {
  const char* value = status ? status : "";
  const std::size_t size = std::min(std::strlen(value), sizeof(login_status_text_) - 1);
  std::memcpy(login_status_text_, value, size);
  login_status_text_[size] = '\0';
  if (login_status_ && ui_) ui_->elem_set_text(core_context_, login_status_, login_status_text_);
}

void RuntimeCore::write_log(LogLevel level, const char* message) noexcept {
  constexpr std::size_t required_size = offsetof(LogService, write) + sizeof(LogService::write);
  if (log_ && log_->header.struct_size >= required_size && log_->write && message)
    log_->write(core_context_, level, message);
}

void RuntimeCore::log_session_state(SessionState state) noexcept {
  if (last_logged_state_ && *last_logged_state_ == state) return;
  last_logged_state_ = state;
  switch (state) {
    case SessionState::Disabled: write_log(LOG_LEVEL_INFO, "RA session state: Disabled"); break;
    case SessionState::WaitingForDisc:
      write_log(LOG_LEVEL_INFO, "RA session state: WaitingForDisc");
      break;
    case SessionState::HashingDisc:
      write_log(LOG_LEVEL_INFO, "RA session state: HashingDisc");
      break;
    case SessionState::UnsupportedDisc:
      write_log(LOG_LEVEL_INFO, "RA session state: UnsupportedDisc");
      break;
    case SessionState::NeedsAuthentication:
      write_log(LOG_LEVEL_INFO, "RA session state: NeedsAuthentication");
      break;
    case SessionState::Authenticating:
      write_log(LOG_LEVEL_INFO, "RA session state: Authenticating");
      break;
    case SessionState::FetchingCatalog:
      write_log(LOG_LEVEL_INFO, "RA session state: FetchingCatalog");
      break;
    case SessionState::StartingSession:
      write_log(LOG_LEVEL_INFO, "RA session state: StartingSession");
      break;
    case SessionState::Active: write_log(LOG_LEVEL_INFO, "RA session state: Active"); break;
    case SessionState::OfflineActive:
      write_log(LOG_LEVEL_INFO, "RA session state: OfflineActive");
      break;
    case SessionState::Blocked: write_log(LOG_LEVEL_WARN, "RA session state: Blocked"); break;
    case SessionState::ShuttingDown:
      write_log(LOG_LEVEL_INFO, "RA session state: ShuttingDown");
      break;
  }
}

void RuntimeCore::log_catalog_completion(const CatalogCompletionInfo& completion) noexcept {
  if (!completion.present) {
    write_log(LOG_LEVEL_WARN, "RA catalog response missing");
    return;
  }
    char message[128] = {};
    std::snprintf(message, sizeof(message), "RA catalog result=%u http=%d bytes=%zu parse=%u",
                  static_cast<unsigned>(completion.result), completion.http_status,
                  completion.body_size, static_cast<unsigned>(completion.parse_result));
  write_log(LOG_LEVEL_WARN, message);
}

void RuntimeCore::set_session_status(SessionState state) {
  const char* status = "RA session: Blocked";
  AccountView account;
  const bool ready = provider_ && account_ &&
                     account_->view(&account) == AccountStateResult::Ok &&
                     state == SessionState::Active;
  if (ready) {
    status = R"(<span class="mod-info-label active">RA-sessie: USA GZ2E01 - Klaar om te spelen</span>)";
  } else {
  switch (state) {
    case SessionState::Disabled: status = "RA session: Disabled"; break;
    case SessionState::WaitingForDisc: status = "RA session: Waiting for disc"; break;
    case SessionState::HashingDisc: status = "RA session: Hashing disc"; break;
    case SessionState::UnsupportedDisc: status = "RA session: Unsupported disc"; break;
    case SessionState::NeedsAuthentication:
      status = "RA session: Needs authentication";
      break;
    case SessionState::Authenticating: status = "RA session: Authenticating"; break;
    case SessionState::FetchingCatalog: status = "RA session: Fetching catalog"; break;
    case SessionState::StartingSession: status = "RA session: Starting session"; break;
    case SessionState::Active: status = "RA session: Active"; break;
    case SessionState::OfflineActive: status = "RA session: Offline active"; break;
    case SessionState::Blocked:
      switch (block_stage_) {
        case BlockStage::ProviderConfiguration:
          status = "RA session: Blocked (provider/configuration)";
          break;
        case BlockStage::CatalogSubmit:
          status = "RA session: Blocked (catalog submit)";
          break;
        case BlockStage::CatalogResponse:
          status = "RA session: Blocked (catalog response)";
          break;
        case BlockStage::StartSessionSubmit:
          status = "RA session: Blocked (start-session submit)";
          break;
        case BlockStage::StartSessionResponse:
          status = "RA session: Blocked (start-session response)";
          break;
        case BlockStage::ActiveSessionReconciliation:
          status = "RA session: Blocked (active-session reconciliation)";
          break;
      }
      break;
    case SessionState::ShuttingDown: status = "RA session: Shutting down"; break;
  }
  }
  const std::size_t size = std::min(std::strlen(status), sizeof(session_status_text_) - 1);
  std::memcpy(session_status_text_, status, size);
  session_status_text_[size] = '\0';
  if (session_status_ && ui_) {
    if (SERVICE_HAS(ui_, UiService, elem_set_rml) && ui_->elem_set_rml)
      ui_->elem_set_rml(core_context_, session_status_, session_status_text_);
    else
      ui_->elem_set_text(core_context_, session_status_, session_status_text_);
  }
}

bool RuntimeCore::sign_in_disabled(ModContext* context, void* user_data) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context)) return true;
  const SessionSnapshot snapshot = runtime->session_.snapshot();
  return !runtime->provider_ || !runtime->account_ || !runtime->login_transport_ ||
         (snapshot.state != SessionState::NeedsAuthentication &&
          snapshot.state != SessionState::WaitingForDisc) ||
         runtime->login_generation_ == std::numeric_limits<std::uint64_t>::max() ||
         (snapshot.state != SessionState::WaitingForDisc &&
          !is_lower_hex_hash(runtime->game_hash_)) ||
         runtime->login_in_flight_ ||
         runtime->login_username_[0] == '\0' || runtime->login_password_[0] == '\0';
}

void RuntimeCore::get_username(ModContext* context, void* user_data, UiControlValue* out) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context) || !out ||
      out->struct_size < sizeof(UiControlValue)) return;
  *out = UI_CONTROL_VALUE_INIT;
  out->string_value = runtime->login_username_;
}

void RuntimeCore::get_password(ModContext* context, void* user_data, UiControlValue* out) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context) || !out) return;
  *out = UI_CONTROL_VALUE_INIT;
  // Older UI minors have no write-only control; never expose the password through their getter.
  out->string_value = "";
}

void RuntimeCore::set_username(ModContext* context, void* user_data, const UiControlValue* value) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context)) return;
  std::memset(runtime->login_username_, 0, sizeof(runtime->login_username_));
  if (!value || value->struct_size < sizeof(UiControlValue) || !value->string_value) return;
  const std::size_t size = strnlen(value->string_value, AccountRecord::kUsernameMax + 1);
  if (size <= AccountRecord::kUsernameMax) {
    std::memcpy(runtime->login_username_, value->string_value, size);
    runtime->login_username_[size] = '\0';
  }
}

void RuntimeCore::set_password(ModContext* context, void* user_data, const UiControlValue* value) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context)) return;
  wipe_secret(runtime->login_password_, sizeof(runtime->login_password_));
  if (!value || value->struct_size < sizeof(UiControlValue) || !value->string_value) return;
  const std::size_t size = strnlen(value->string_value, AccountRecord::kUsernameMax + 1);
  if (size <= AccountRecord::kUsernameMax) {
    std::memcpy(runtime->login_password_, value->string_value, size);
  }
}

void RuntimeCore::press_sign_in(ModContext* context, void* user_data) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context)) return;
  if (!runtime->login_transport_) {
    runtime->set_login_status("Network unavailable");
    return;
  }
  if (runtime->login_generation_ == std::numeric_limits<std::uint64_t>::max()) {
    runtime->invalidate_login();
    runtime->set_login_status("Sign-in unavailable");
    return;
  }
  if (sign_in_disabled(context, user_data)) return;
  protocol::OwnedRequest request;
  const std::uint64_t generation = ++runtime->login_generation_;
  {
    std::lock_guard<std::mutex> lock(runtime->completion_mutex_);
    runtime->login_completion_.reset();
    runtime->accepted_login_generation_ = generation;
  }
  const auto result = protocol::build_login_request(
      runtime->login_username_, runtime->login_password_, request);
  wipe_secret(runtime->login_password_, sizeof(runtime->login_password_));
  if (result != protocol::ProtocolResult::Ok) {
    {
      std::lock_guard<std::mutex> lock(runtime->completion_mutex_);
      runtime->accepted_login_generation_ = 0;
    }
    runtime->set_login_status("Sign-in failed");
    return;
  }
  runtime->login_in_flight_ = true;
  runtime->set_login_status("Signing in");
  if (!runtime->login_transport_->submit({generation, std::move(request)})) {
    runtime->login_in_flight_ = false;
    {
      std::lock_guard<std::mutex> lock(runtime->completion_mutex_);
      runtime->accepted_login_generation_ = 0;
    }
    runtime->set_login_status("Sign-in unavailable");
  }
}

ModResult RuntimeCore::build_login_panel(
    ModContext* context, UiElementHandle pane, void* user_data, ModError*) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context) || !pane) return MOD_UNAVAILABLE;
  runtime->login_status_ = 0;
  runtime->session_status_ = 0;
  AccountView account_view;
  if (runtime->account_ && runtime->account_->view(&account_view) == AccountStateResult::Ok &&
      account_view.username_size != 0) {
    std::memset(runtime->login_username_, 0, sizeof(runtime->login_username_));
    const std::size_t size =
        std::min<std::size_t>(account_view.username_size, AccountRecord::kUsernameMax);
    std::memcpy(runtime->login_username_, account_view.username, size);
    runtime->login_username_[size] = '\0';
    runtime->set_login_status("Signed in");
  }
  runtime->set_session_status(runtime->session_.snapshot().state);
  UiControlDesc username = UI_CONTROL_DESC_INIT;
  username.kind = UI_CONTROL_STRING;
  username.label = "Username";
  username.binding = UI_BINDING_CALLBACKS;
  username.get = get_username;
  username.set = set_username;
  username.user_data = runtime;
  username.max_length = AccountRecord::kUsernameMax;
  UiControlDesc password = UI_CONTROL_DESC_INIT;
#if defined(__has_include) && __has_include(<mods/meta.hpp>)
  const bool supports_secret_control = UI_SERVICE_MINOR >= 2u &&
                                       runtime->ui_->header.minor_version >= 2u;
#else
  const bool supports_secret_control = runtime->ui_->header.minor_version >= UI_SERVICE_MINOR;
#endif
  // The enum value is appended by UI service minor 2; using its ABI value also compiles against
  // older SDK headers that predate the named constant.
  password.kind = supports_secret_control ? static_cast<UiControlKind>(5) : UI_CONTROL_STRING;
  password.label = "Password";
  password.binding = UI_BINDING_CALLBACKS;
  password.get = supports_secret_control ? nullptr : get_password;
  password.set = set_password;
  password.user_data = runtime;
  password.max_length = AccountRecord::kUsernameMax;
  UiControlDesc button = UI_CONTROL_DESC_INIT;
  button.kind = UI_CONTROL_BUTTON;
  button.label = "Sign in";
  button.on_pressed = press_sign_in;
  button.is_disabled = sign_in_disabled;
  button.user_data = runtime;
  UiElementHandle ignored = 0;
  UiElementHandle login_status = 0;
  UiElementHandle session_status = 0;
  if (runtime->ui_->pane_add_control(runtime->core_context_, pane, &username, &ignored) != MOD_OK ||
      runtime->ui_->pane_add_control(runtime->core_context_, pane, &password, &ignored) != MOD_OK ||
      runtime->ui_->pane_add_control(runtime->core_context_, pane, &button, &ignored) != MOD_OK ||
      runtime->ui_->pane_add_text(runtime->core_context_, pane, runtime->login_status_text_,
                                  &login_status) != MOD_OK ||
      (SERVICE_HAS(runtime->ui_, UiService, pane_add_rml)
           ? runtime->ui_->pane_add_rml(runtime->core_context_, pane,
                                        runtime->session_status_text_, &session_status)
           : runtime->ui_->pane_add_text(runtime->core_context_, pane,
                                          runtime->session_status_text_, &session_status)) != MOD_OK)
    return MOD_ERROR;
  runtime->login_status_ = login_status;
  runtime->session_status_ = session_status;
  return MOD_OK;
}

ModResult RuntimeCore::update_login_panel(ModContext* context, void* user_data, ModError*) {
  auto* runtime = static_cast<RuntimeCore*>(user_data);
  if (!runtime || !runtime->valid_ui_context(context)) return MOD_UNAVAILABLE;
  runtime->consume_login_completion();
  runtime->set_session_status(runtime->session_.snapshot().state);
  return MOD_OK;
}

bool RuntimeCore::register_login_panel() {
  UiModsPanelDesc panel = UI_MODS_PANEL_DESC_INIT;
  panel.build = build_login_panel;
  panel.update = update_login_panel;
  panel.user_data = this;
  return ui_->register_mods_panel(core_context_, &panel) == MOD_OK;
}

void RuntimeCore::consume_login_completion() {
  std::optional<LoginTransportCompletion> completion;
  {
    std::lock_guard<std::mutex> lock(completion_mutex_);
    if (login_completion_) {
      completion = std::move(login_completion_);
      login_completion_.reset();
      accepted_login_generation_ = 0;
    }
  }
  if (!completion || completion->generation != login_generation_ || !login_in_flight_) return;
  login_in_flight_ = false;
  if (completion->result != LoginTransportResult::Success) {
    switch (completion->result) {
      case LoginTransportResult::Rejected:
        set_login_status("Sign-in rejected");
        break;
      case LoginTransportResult::Unavailable:
        set_login_status("Network unavailable");
        break;
      case LoginTransportResult::Failed:
        set_login_status("Sign-in response failed");
        break;
      case LoginTransportResult::Success:
        break;
    }
    return;
  }
  const SessionSnapshot snapshot = session_.snapshot();
  if (!provider_ || !account_ ||
      (snapshot.state != SessionState::NeedsAuthentication &&
       snapshot.state != SessionState::WaitingForDisc)) {
    set_login_status("Sign-in unavailable");
    return;
  }
  if (account_->store(std::move(completion->account)) != AccountStateResult::Ok) {
    set_login_status("Sign-in storage failed");
    return;
  }
  if (snapshot.state == SessionState::WaitingForDisc || !is_lower_hex_hash(game_hash_)) {
    set_login_status("Signed in");
    return;
  }
  auto outcome = orchestrator_->begin({provider_->game_id, std::string_view(game_hash_)});
  if (outcome.result == OrchestratorBeginResult::RequestReady && outcome.catalog &&
      catalog_transport_ && catalog_transport_->submit(std::move(*outcome.catalog))) {
    write_log(LOG_LEVEL_INFO, "RA catalog request submitted after sign-in");
    set_login_status("Signed in");
    return;
  }
  if (outcome.result == OrchestratorBeginResult::NeedsAuthentication) {
    write_log(LOG_LEVEL_WARN, "RA session waiting for authentication");
    set_login_status("Signed in");
    return;
  }
  write_log(LOG_LEVEL_WARN, "RA catalog request was not submitted after sign-in");
  force_blocked();
  set_login_status("Sign-in unavailable");
}

bool RuntimeCore::build_intent_identity(IntentStoreIdentity& identity) const noexcept {
  try {
    AccountView account_view;
    if (!provider_ || !account_ || account_->view(&account_view) != AccountStateResult::Ok ||
        !account_view.username || account_view.username_size == 0 ||
        account_view.username_size > AccountRecord::kUsernameMax ||
        !is_lower_hex_hash(game_hash_))
      return false;
    std::vector<std::uint8_t> bytes;
    static constexpr std::uint8_t prefix[] = "dusklight.ra.intent.account.v1";
    bytes.insert(bytes.end(), std::begin(prefix), std::end(prefix) - 1);
    bytes.push_back(0);
    for (unsigned shift = 0; shift != 4; ++shift)
      bytes.push_back(static_cast<std::uint8_t>(account_view.username_size >> (shift * 8)));
    bytes.insert(bytes.end(), account_view.username,
                 account_view.username + account_view.username_size);
    identity.account_digest = sha256(bytes.data(), bytes.size());
    identity.game_id = provider_->game_id;
    std::copy(game_hash_, game_hash_ + 32, identity.game_hash.begin());
    return true;
  } catch (...) {
    return false;
  }
}

bool RuntimeCore::reconcile_active_session(const SessionSnapshot& snapshot) {
  try {
    if (snapshot.state != SessionState::Active || snapshot.generation == 0 ||
        !provider_ || !orchestrator_ || !is_lower_hex_hash(game_hash_) ||
        !persistent_storage_ || !valid_http_service())
      return false;
    IntentStoreIdentity identity;
    if (!build_intent_identity(identity)) return false;
    const SessionOrchestratorSnapshot orchestration = orchestrator_->snapshot();
    if (orchestration.catalog_source != CatalogSource::Fresh ||
        orchestration.mapping_statuses.size() != provider_->submission_mappings.size())
      return false;
    std::vector<IntentMappingRevision> mappings;
    mappings.reserve(provider_->submission_mappings.size());
    for (std::size_t index = 0; index < provider_->submission_mappings.size(); ++index) {
      const auto& mapping = provider_->submission_mappings[index];
      if (mapping.live_ready &&
          orchestration.mapping_statuses[index] == MappingDefinitionStatus::Matched)
        mappings.push_back({mapping.achievement_id, mapping.revision});
    }
    auto candidate = std::make_unique<IntentStore>(core_context_, persistent_storage_, identity);
    const IntentStoreResult loaded = candidate->load();
    if (loaded != IntentStoreResult::Ok && loaded != IntentStoreResult::NotFound) return false;
    if (candidate->reconcile(snapshot.remote_unlocks, mappings) != IntentStoreResult::Ok)
      return false;
    auto scheduler =
        std::make_unique<AwardScheduler>(core_context_, *http_, *candidate, snapshot.generation);
    auto ping = std::make_unique<PingScheduler>(core_context_, *http_, snapshot.generation);
    award_scheduler_.reset();
    ping_scheduler_.reset();
    intent_store_ = std::move(candidate);
    award_scheduler_ = std::move(scheduler);
    ping_scheduler_ = std::move(ping);
    intent_identity_ = identity;
    intents_ready_generation_ = snapshot.generation;
    return true;
  } catch (...) {
    return false;
  }
}

void RuntimeCore::force_blocked(BlockStage stage) {
  invalidate_transports();
  if (orchestrator_) orchestrator_->invalidate();
  else session_.invalidate();
  cancel_worker();
  forced_blocked_ = true;
  block_stage_ = stage;
  clear_presented_disc();
}

void RuntimeCore::return_to_waiting() {
  invalidate_transports();
  cancel_worker();
  clear_presented_disc();
  if (orchestrator_) {
    if (!orchestrator_->invalidate()) forced_blocked_ = true;
  } else if (!invalidate_session()) {
    forced_blocked_ = true;
  }
}

void RuntimeCore::block_hashing_disc() {
  invalidate_transports();
  cancel_worker();
  clear_presented_disc();
  if (!session_.block_hashing_disc()) {
    forced_blocked_ = true;
  }
}

ModResult RuntimeCore::register_provider(
    ModContext* context, const RaProviderDesc* descriptor, std::uint64_t* out_handle) {
  if (out_handle) *out_handle = RA_AWARD_INVALID_HANDLE;
  if (!context || !descriptor || !out_handle ||
      descriptor->struct_size < RA_PROVIDER_DESC_V1_SIZE)
    return MOD_INVALID_ARGUMENT;
  if (!on_creator_thread() || !initialized_) return MOD_UNAVAILABLE;
  if (!valid_descriptor(*descriptor)) {
    if (descriptor->console_id != 0 && descriptor->console_id != RC_CONSOLE_GAMECUBE)
      return MOD_UNSUPPORTED;
    return MOD_INVALID_ARGUMENT;
  }
  if (provider_) return MOD_CONFLICT;
  if (!valid_http_service() || !persistent_storage_ || !secret_storage_)
    return MOD_UNAVAILABLE;
  if (session_.snapshot().generation == std::numeric_limits<std::uint64_t>::max()) {
    force_blocked(BlockStage::ProviderConfiguration);
    return MOD_ERROR;
  }
  if (forced_blocked_ || next_handle_ == std::numeric_limits<std::uint64_t>::max() ||
      provider_generation_ == std::numeric_limits<std::uint64_t>::max()) {
    force_blocked(BlockStage::ProviderConfiguration);
    return MOD_ERROR;
  }

  const char* mod_id = host_->mod_id(context);
  const char* mod_version = host_->mod_version(context);
  if (!mod_id || !mod_id[0] || !mod_version || !mod_version[0]) return MOD_INVALID_ARGUMENT;

  Provider provider;
  std::vector<MappingDefinition> mappings;
  provider.owner = context;
  provider.handle = next_handle_;
  provider.game_id = descriptor->game_id;
  try {
    provider.allowed_hashes.reserve(descriptor->allowed_hash_count);
    for (std::size_t index = 0; index < descriptor->allowed_hash_count; ++index)
      provider.allowed_hashes.emplace_back(descriptor->allowed_hashes[index]);
    mappings.reserve(descriptor->mapping_count);
    provider.submission_mappings.reserve(descriptor->mapping_count);
    for (std::size_t index = 0; index < descriptor->mapping_count; ++index) {
      MappingDefinition mapping;
      mapping.achievement_id = descriptor->mappings[index].achievement_id;
      std::copy(std::begin(descriptor->mappings[index].expected_definition_sha256),
                std::end(descriptor->mappings[index].expected_definition_sha256),
                mapping.expected_digest.begin());
      const bool has_revision_array =
          has_field(descriptor->struct_size, offsetof(RaProviderDesc, mapping_revisions),
                    sizeof(descriptor->mapping_revisions));
      const bool has_flags_array =
          has_field(descriptor->struct_size, offsetof(RaProviderDesc, mapping_flags),
                    sizeof(descriptor->mapping_flags));
      mappings.push_back(mapping);
      Provider::SubmissionMapping submission;
      submission.achievement_id = mapping.achievement_id;
      if (has_revision_array && has_flags_array && descriptor->mapping_revisions &&
          descriptor->mapping_flags && (descriptor->mapping_flags[index] & RA_MAPPING_LIVE_READY) &&
          valid_revision(descriptor->mapping_revisions[index], submission.revision)) {
        submission.live_ready = true;
      }
      provider.submission_mappings.push_back(std::move(submission));
    }
  } catch (const std::bad_alloc&) {
    return MOD_ERROR;
  }
  try {
    auto account = std::make_unique<AccountState>(core_context_, secret_storage_);
    auto catalog = std::make_unique<CatalogState>(core_context_, persistent_storage_);
    auto orchestrator =
        std::make_unique<SessionOrchestrator>(
            session_, *account, *catalog, std::move(mappings));
    auto catalog_transport =
        std::make_unique<CatalogTransport>(*orchestrator, core_context_, *http_);
    auto start_transport =
        std::make_unique<StartSessionTransport>(session_, core_context_, *http_);
    if (!catalog_transport->ready() || !start_transport->ready()) return MOD_ERROR;
    if (!invalidate_session() || !increment_provider_generation()) return MOD_ERROR;
    account_ = std::move(account);
    catalog_ = std::move(catalog);
    orchestrator_ = std::move(orchestrator);
    catalog_transport_ = std::move(catalog_transport);
    start_transport_ = std::move(start_transport);
  } catch (...) {
    return MOD_ERROR;
  }
  // ponytail: one provider avoids an unneeded registry; multi-provider support needs no ABI change.
  provider_ = std::move(provider);
  ++next_handle_;
  cancelled_.store(false, std::memory_order_release);
  *out_handle = provider_->handle;
#ifndef RA_CORE_HASH_TEST_MODE
  if (!force_usa_game()) force_blocked(BlockStage::ProviderConfiguration);
#endif
  return MOD_OK;
}

ModResult RuntimeCore::unregister_provider(ModContext* context, std::uint64_t handle) {
  if (!context || handle == RA_AWARD_INVALID_HANDLE) return MOD_INVALID_ARGUMENT;
  if (!on_creator_thread() || !initialized_) return MOD_UNAVAILABLE;
  if (!provider_ || provider_->owner != context || provider_->handle != handle)
    return MOD_INVALID_ARGUMENT;
  if (!increment_provider_generation()) {
    clear_provider();
    force_blocked();
    return MOD_ERROR;
  }
  cancel_worker();
  clear_provider();
  return MOD_OK;
}

RaSessionState RuntimeCore::public_state(SessionState state) const noexcept {
  if (forced_blocked_) return RA_SESSION_BLOCKED;
  switch (state) {
    case SessionState::Disabled: return RA_SESSION_DISABLED;
    case SessionState::WaitingForDisc: return RA_SESSION_WAITING_FOR_DISC;
    case SessionState::HashingDisc: return RA_SESSION_HASHING_DISC;
    case SessionState::UnsupportedDisc: return RA_SESSION_UNSUPPORTED_DISC;
    case SessionState::NeedsAuthentication: return RA_SESSION_NEEDS_AUTHENTICATION;
    case SessionState::Authenticating: return RA_SESSION_AUTHENTICATING;
    case SessionState::FetchingCatalog: return RA_SESSION_FETCHING_CATALOG;
    case SessionState::StartingSession: return RA_SESSION_STARTING_SESSION;
    case SessionState::Active: return RA_SESSION_ACTIVE;
    case SessionState::OfflineActive: return RA_SESSION_OFFLINE_ACTIVE;
    case SessionState::Blocked: return RA_SESSION_BLOCKED;
    case SessionState::ShuttingDown: return RA_SESSION_SHUTTING_DOWN;
  }
  return RA_SESSION_BLOCKED;
}

ModResult RuntimeCore::get_state(
    ModContext* context, std::uint64_t handle, RaProviderState* out_state) const {
  if (!out_state || out_state->struct_size < sizeof(RaProviderState)) return MOD_INVALID_ARGUMENT;
  const std::uint32_t struct_size = out_state->struct_size;
  *out_state = RA_PROVIDER_STATE_INIT;
  out_state->struct_size = struct_size;
  if (!context || handle == RA_AWARD_INVALID_HANDLE) return MOD_INVALID_ARGUMENT;
  if (!on_creator_thread() || !initialized_) return MOD_UNAVAILABLE;
  if (!provider_ || provider_->owner != context || provider_->handle != handle)
    return MOD_INVALID_ARGUMENT;

  const SessionSnapshot snapshot = session_.snapshot();
  out_state->session_state = public_state(snapshot.state);
  out_state->session_generation = snapshot.generation;
  out_state->provider_generation = provider_generation_;
  out_state->disc_generation = disc_generation_;
  out_state->game_id = provider_->game_id;
  std::memcpy(out_state->disc_id, disc_id_, sizeof(disc_id_));
  std::memcpy(out_state->game_hash, game_hash_, sizeof(game_hash_));
  return MOD_OK;
}

ModResult RuntimeCore::submit_fact(
    ModContext* context, std::uint64_t handle, const RaFactSubmission* fact) noexcept {
  try {
    if (!fact) return MOD_INVALID_ARGUMENT;
    if (!on_creator_thread() || !initialized_) return MOD_UNAVAILABLE;
    if (!provider_ || provider_->owner != context || provider_->handle != handle)
      return MOD_INVALID_ARGUMENT;
    const SessionSnapshot snapshot = session_.snapshot();
    if (snapshot.state != SessionState::Active || forced_blocked_ ||
        !intents_ready_generation_ || *intents_ready_generation_ != snapshot.generation)
      return MOD_UNAVAILABLE;
    IntentStoreIdentity current_identity;
    if (!build_intent_identity(current_identity) || !intent_store_ || !intent_identity_ ||
        !same_identity(*intent_identity_, current_identity))
      return MOD_UNAVAILABLE;
    if (fact->struct_size < sizeof(RaFactSubmission) || fact->achievement_id == 0 ||
        fact->occurred_at_unix_ms == 0 || fact->monotonic_sequence == 0 ||
        !fact->evidence || fact->evidence_size == 0 ||
        fact->evidence_size > IntentStore::kMaxEvidence)
      return MOD_INVALID_ARGUMENT;
    bool fingerprint_empty = true;
    for (const auto byte : fact->fact_fingerprint) fingerprint_empty &= byte == 0;
    if (fingerprint_empty) return MOD_INVALID_ARGUMENT;
    const auto mapping = std::find_if(provider_->submission_mappings.begin(),
        provider_->submission_mappings.end(),
        [fact](const Provider::SubmissionMapping& item) {
          return item.achievement_id == fact->achievement_id;
        });
    if (mapping == provider_->submission_mappings.end() || !mapping->live_ready)
      return MOD_UNAVAILABLE;
    const std::size_t mapping_index =
        static_cast<std::size_t>(mapping - provider_->submission_mappings.begin());
    if (!orchestrator_) return MOD_UNAVAILABLE;
    const SessionOrchestratorSnapshot orchestrator = orchestrator_->snapshot();
    if (mapping_index >= orchestrator.mapping_statuses.size() ||
        orchestrator.mapping_statuses[mapping_index] != MappingDefinitionStatus::Matched)
      return MOD_UNAVAILABLE;
    if (std::binary_search(snapshot.remote_unlocks.begin(), snapshot.remote_unlocks.end(),
                           fact->achievement_id))
      return MOD_CONFLICT;
    std::vector<std::uint8_t> evidence(fact->evidence, fact->evidence + fact->evidence_size);
    DurableIntent intent;
    intent.achievement_id = fact->achievement_id;
    std::copy(std::begin(fact->fact_fingerprint), std::end(fact->fact_fingerprint),
              intent.fact_fingerprint.begin());
    intent.fact_time_unix_ms = fact->occurred_at_unix_ms;
    intent.sequence = fact->monotonic_sequence;
    intent.mapping_revision = mapping->revision;
    intent.evidence = std::move(evidence);
    switch (intent_store_->append_durable(intent)) {
      case IntentStoreResult::Ok:
        write_log(LOG_LEVEL_INFO, "RA achievement fact queued");
        return MOD_OK;
      case IntentStoreResult::DuplicateAchievement:
      case IntentStoreResult::DuplicateFingerprint: return MOD_CONFLICT;
      case IntentStoreResult::InvalidArgument: return MOD_INVALID_ARGUMENT;
      default: return MOD_ERROR;
    }
  } catch (...) {
    return MOD_ERROR;
  }
}

bool RuntimeCore::valid_disc_info(const DiscInfo& info) const noexcept {
  return info.struct_size == sizeof(DiscInfo) && info.logical_size != 0 && info.generation != 0 &&
         is_valid_disc_id(info.game_id);
}

bool RuntimeCore::poll_disc(DiscInfo& out_info, DiscResult& out_result) const {
  out_info = DISC_INFO_INIT;
  if (!disc_) {
    out_result = DISC_UNAVAILABLE;
    return false;
  }
  out_result = disc_->get_info(core_context_, &out_info);
  return out_result == DISC_OK && valid_disc_info(out_info);
}

bool RuntimeCore::start_hash(const DiscInfo& info) {
  join_completed_worker();
  if (worker_.joinable()) return false;
  if (!session_.begin_hashing_disc()) return false;

  clear_presented_disc();
  disc_generation_ = info.generation;
  logical_size_ = info.logical_size;
  std::memcpy(disc_id_, info.game_id, sizeof(disc_id_));
  cancelled_.store(false, std::memory_order_release);
  const SessionSnapshot snapshot = session_.snapshot();
  Job job{snapshot.generation, provider_generation_, provider_->handle, info.generation,
          info.logical_size};
  try {
    worker_ = std::thread([this, job] { run_job(job); });
  } catch (const std::system_error&) {
    block_hashing_disc();
    return false;
  }
  return true;
}

bool RuntimeCore::force_usa_game() {
  if (!provider_ || provider_->game_id != kForcedGameId || !session_.accept_forced_game())
    return false;
  clear_presented_disc();
  disc_generation_ = 1;
  logical_size_ = 1;
  std::memcpy(disc_id_, kForcedDiscId, sizeof(disc_id_));
  std::memcpy(game_hash_, kForcedGameHash, sizeof(game_hash_));
  if (orchestrator_ && provider_) {
    auto outcome = orchestrator_->begin(
        protocol::GameView{kForcedGameId, std::string_view(game_hash_)});
    if (outcome.result == OrchestratorBeginResult::RequestReady && outcome.catalog &&
        catalog_transport_ && catalog_transport_->submit(std::move(*outcome.catalog))) {
      write_log(LOG_LEVEL_INFO, "RA catalog request submitted");
      return true;
    }
    if (outcome.result == OrchestratorBeginResult::NeedsAuthentication) {
      write_log(LOG_LEVEL_WARN, "RA session waiting for authentication");
      return true;
    }
    write_log(LOG_LEVEL_WARN, "RA catalog request was not submitted");
    force_blocked(BlockStage::CatalogSubmit);
    return false;
  }
  return true;
}

void RuntimeCore::run_job(Job job) {
  DiscAdapter adapter(disc_, core_context_, job.disc_generation, job.logical_size, cancelled_);
  Completion completion;
  completion.job = job;
  completion.hashed = disc::hash_gamecube(adapter.view(), completion.hash);
  completion.disc_result = adapter.result();
  {
    std::lock_guard<std::mutex> lock(completion_mutex_);
    if (accepting_posts_) completion_ = completion;
  }
  worker_completed_.store(true, std::memory_order_release);
}

bool RuntimeCore::matches_provider_hash(const char hash[33]) const {
  return provider_ && std::any_of(provider_->allowed_hashes.begin(), provider_->allowed_hashes.end(),
      [hash](const std::string& candidate) { return candidate == hash; });
}

void RuntimeCore::consume_completion(const DiscInfo& current_info) {
  std::optional<Completion> completion;
  {
    std::lock_guard<std::mutex> lock(completion_mutex_);
    if (completion_) {
      completion = std::move(completion_);
      completion_.reset();
    }
  }
  if (!completion || !provider_) return;

  const SessionSnapshot snapshot = session_.snapshot();
  if (snapshot.state != SessionState::HashingDisc ||
      completion->job.session_generation != snapshot.generation ||
      completion->job.provider_generation != provider_generation_ ||
      completion->job.provider_handle != provider_->handle ||
      completion->job.disc_generation != disc_generation_ ||
      current_info.generation != disc_generation_ || current_info.logical_size != logical_size_)
    return;

  if (!completion->hashed) {
    if (completion->disc_result == DISC_UNAVAILABLE ||
        completion->disc_result == DISC_GENERATION_CHANGED) {
      return_to_waiting();
    } else {
      block_hashing_disc();
    }
    return;
  }

  std::memcpy(game_hash_, completion->hash, sizeof(game_hash_));
  if (matches_provider_hash(game_hash_)) {
    if (!session_.require_authentication()) {
      force_blocked();
    } else if (orchestrator_ && provider_) {
      auto outcome = orchestrator_->begin(
          protocol::GameView{provider_->game_id, std::string_view(game_hash_)});
      switch (outcome.result) {
        case OrchestratorBeginResult::RequestReady:
          if (!outcome.catalog || !catalog_transport_ ||
              !catalog_transport_->submit(std::move(*outcome.catalog)))
            force_blocked(BlockStage::CatalogSubmit);
          break;
        case OrchestratorBeginResult::NeedsAuthentication:
          break;
        case OrchestratorBeginResult::AccountUnavailable:
        case OrchestratorBeginResult::InvalidConfiguration:
        case OrchestratorBeginResult::InvalidState:
        case OrchestratorBeginResult::Blocked:
          force_blocked(BlockStage::ProviderConfiguration);
          break;
      }
    }
  } else if (!session_.reject_disc()) {
    force_blocked();
  }
}

ModResult RuntimeCore::update() {
  if (!on_creator_thread() || !initialized_) return MOD_UNAVAILABLE;
  join_completed_worker();
  consume_login_completion();
  if (frame_counter_ != std::numeric_limits<std::uint64_t>::max()) ++frame_counter_;

  const SessionSnapshot snapshot = session_.snapshot();
  log_session_state(snapshot.state);
  if (!provider_ || forced_blocked_) return MOD_OK;
  const bool has_active_disc = disc_generation_ != 0;
  if (is_terminal_for_disc(snapshot.state))
    return MOD_OK;
  if (snapshot.state != SessionState::WaitingForDisc && !has_active_disc) return MOD_OK;

  if (snapshot.state == SessionState::WaitingForDisc) {
#ifdef RA_CORE_HASH_TEST_MODE
    DiscInfo info = DISC_INFO_INIT;
    DiscResult result = DISC_OK;
    if (!poll_disc(info, result)) {
      if (result != DISC_UNAVAILABLE && result != DISC_GENERATION_CHANGED)
        block_hashing_disc();
      return MOD_OK;
    }
    start_hash(info);
#else
    if (!force_usa_game()) force_blocked(BlockStage::ProviderConfiguration);
#endif
    return MOD_OK;
  }
#ifdef RA_CORE_HASH_TEST_MODE
  DiscInfo info = DISC_INFO_INIT;
  DiscResult result = DISC_OK;
  if (!poll_disc(info, result)) {
    if (result == DISC_UNAVAILABLE || result == DISC_GENERATION_CHANGED) {
      if (has_active_disc) return_to_waiting();
    } else {
      block_hashing_disc();
    }
    return MOD_OK;
  }
  if (info.generation != disc_generation_ || info.logical_size != logical_size_ ||
      std::memcmp(info.game_id, disc_id_, sizeof(disc_id_)) != 0) {
    return_to_waiting();
    return MOD_OK;
  }
  if (snapshot.state == SessionState::HashingDisc) consume_completion(info);
#endif
  if (orchestrator_ && snapshot.state != SessionState::WaitingForDisc &&
      session_.snapshot().state != SessionState::Blocked) {
    auto outcome = orchestrator_->pump();
    if (session_.snapshot().state == SessionState::Blocked &&
        snapshot.state == SessionState::FetchingCatalog) {
      log_catalog_completion(orchestrator_->last_catalog_completion());
      force_blocked(BlockStage::CatalogResponse);
    }
    if (outcome.start_session) {
      const bool submitted = start_transport_ && start_transport_->ready() &&
                             start_transport_->submit(std::move(*outcome.start_session));
      if (submitted)
        write_log(LOG_LEVEL_INFO, "RA start-session request submitted");
      else {
        write_log(LOG_LEVEL_WARN, "RA start-session request was not submitted");
        force_blocked(BlockStage::StartSessionSubmit);
      }
    }
  }
  if (session_.snapshot().state == SessionState::Blocked && snapshot.state == SessionState::StartingSession)
    force_blocked(BlockStage::StartSessionResponse);
  const SessionSnapshot current = session_.snapshot();
  if (current.state == SessionState::Active &&
      (!intents_ready_generation_ || *intents_ready_generation_ != current.generation) &&
      !reconcile_active_session(current)) {
    write_log(LOG_LEVEL_WARN, "RA active session reconciliation failed");
    force_blocked(BlockStage::ActiveSessionReconciliation);
  }
  const SessionSnapshot ready = session_.snapshot();
  if (ready.state == SessionState::Active && ping_scheduler_ && account_) {
    AccountView account;
    if (account_->view(&account) == AccountStateResult::Ok) {
      const protocol::AccountView ping_account{
          std::string_view(reinterpret_cast<const char*>(account.username), account.username_size),
          std::string_view(reinterpret_cast<const char*>(account.token), account.token_size)};
      const auto result = ping_scheduler_->pump(
          PingSessionState::Active,
          static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
              std::chrono::steady_clock::now().time_since_epoch()).count()),
          frame_counter_, ping_account);
      if (result == PingSchedulerResult::Submitted)
        write_log(LOG_LEVEL_INFO, "RA ping request submitted");
      PingTransportCompletion completion;
      if (ping_scheduler_->take_completion(&completion)) {
        if (completion.outcome == PingTransportOutcome::Response &&
            completion.response.result == protocol::PingResult::Accepted) {
          write_log(LOG_LEVEL_INFO, "RA ping accepted; currently playing is active");
        } else if (completion.outcome == PingTransportOutcome::Response &&
                   completion.response.result == protocol::PingResult::Transient) {
          write_log(LOG_LEVEL_WARN, "RA ping transient response");
        } else {
          write_log(LOG_LEVEL_WARN, "RA ping was not accepted");
        }
      }
    }
  }
  if (ready.state == SessionState::Active && award_scheduler_ &&
      intents_ready_generation_ && *intents_ready_generation_ == ready.generation) {
    AccountView account;
    AwardSchedulerResult result = AwardSchedulerResult::InvalidState;
    if (account_ && account_->view(&account) == AccountStateResult::Ok) {
      result = award_scheduler_->pump();
      if (result == AwardSchedulerResult::Confirmed)
        write_log(LOG_LEVEL_INFO, "RA achievement award confirmed");
      if (result != AwardSchedulerResult::Blocked &&
          result != AwardSchedulerResult::PermanentFailure &&
          result != AwardSchedulerResult::InvalidState) {
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        if (now > 0) {
          result = award_scheduler_->schedule_next(
              {std::string_view(reinterpret_cast<const char*>(account.username),
                                account.username_size),
               std::string_view(reinterpret_cast<const char*>(account.token),
                                account.token_size)},
              static_cast<std::uint64_t>(now));
          if (result == AwardSchedulerResult::Submitted)
            write_log(LOG_LEVEL_INFO, "RA achievement award request submitted");
        } else {
          result = AwardSchedulerResult::InvalidState;
        }
      }
    }
    if (result == AwardSchedulerResult::Blocked ||
        result == AwardSchedulerResult::PermanentFailure ||
        result == AwardSchedulerResult::InvalidState)
      award_scheduler_.reset();
  }
  return MOD_OK;
}

void RuntimeCore::on_lifecycle(
    ModContext* context, ModContext* subject, ModLifecycleEvent event) {
  if (!on_creator_thread() || !initialized_ || context != core_context_ ||
      event != MOD_LIFECYCLE_DETACHED || !provider_ || provider_->owner != subject)
    return;
  if (!increment_provider_generation()) {
    clear_provider();
    force_blocked();
    return;
  }
  cancel_worker();
  clear_provider();
  // clear_provider invalidates transports, inbox, and SessionCore in that order.
}

ModResult RuntimeCore::shutdown() {
  if (!on_creator_thread() || !initialized_) return MOD_UNAVAILABLE;
  {
    std::lock_guard<std::mutex> lock(completion_mutex_);
    accepting_posts_ = false;
    completion_.reset();
  }
  cancel_worker();
  if (lifecycle_handle_ != 0) {
    host_->unwatch_mod_lifecycle(core_context_, lifecycle_handle_);
    lifecycle_handle_ = 0;
  }
  if (worker_.joinable()) worker_.join();
  worker_completed_.store(false, std::memory_order_release);
  const bool shutdown_ok = clear_provider(true);
  initialized_ = false;
  persistent_storage_ = nullptr;
  secret_storage_ = nullptr;
  fallback_storage_.reset();
  return shutdown_ok ? MOD_OK : MOD_ERROR;
}

}  // namespace dusk::ra::core
