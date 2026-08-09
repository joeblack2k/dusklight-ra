#pragma once

#include "ra/award_service.h"
#include "account_state.hpp"
#include "award_scheduler.hpp"
#include "catalog_state.hpp"
#include "catalog_transport.hpp"
#include "file_storage.hpp"
#include "ping_scheduler.hpp"
#include "session_orchestrator.hpp"
#include "start_session_transport.hpp"
#include "session_core.hpp"
#include "intent_store.hpp"
#include "login_transport.hpp"

#include "mods/svc/disc.h"
#include "mods/svc/host.h"
#include "mods/svc/http.h"
#include "mods/svc/log.h"
#include "mods/svc/persistent_storage.h"
#include "mods/svc/secret_storage.h"
#include "mods/svc/ui.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace dusk::ra::core {

class RuntimeCore final : public LoginTransportSink {
 public:
  enum class BlockStage {
    ProviderConfiguration,
    CatalogSubmit,
    CatalogResponse,
    StartSessionSubmit,
    StartSessionResponse,
    ActiveSessionReconciliation,
  };

  RuntimeCore(const HostService* host, const DiscService* disc, const HttpService* http,
              const PersistentStorageService* persistent, const SecretStorageService* secret,
              ModContext* core_context, const UiService* ui = nullptr,
              const LogService* log = nullptr);
  ~RuntimeCore();

  ModResult initialize();
  ModResult register_provider(
      ModContext* context, const RaProviderDesc* descriptor, std::uint64_t* out_handle);
  ModResult unregister_provider(ModContext* context, std::uint64_t handle);
  ModResult get_state(ModContext* context, std::uint64_t handle, RaProviderState* out_state) const;
  ModResult submit_fact(ModContext* context, std::uint64_t handle,
                        const RaFactSubmission* fact) noexcept;
  ModResult update();
  ModResult shutdown();
  void on_lifecycle(ModContext* context, ModContext* subject, ModLifecycleEvent event);
  void post_login_completion(LoginTransportCompletion completion) noexcept override;

 private:
  struct Provider {
    ModContext* owner = nullptr;
    std::uint64_t handle = RA_AWARD_INVALID_HANDLE;
    std::uint32_t game_id = 0;
    std::vector<std::string> allowed_hashes;
    struct SubmissionMapping {
      std::uint32_t achievement_id = 0;
      std::string revision;
      bool live_ready = false;
    };
    std::vector<SubmissionMapping> submission_mappings;
  };

  struct Job {
    std::uint64_t session_generation = 0;
    std::uint64_t provider_generation = 0;
    std::uint64_t provider_handle = RA_AWARD_INVALID_HANDLE;
    std::uint64_t disc_generation = 0;
    std::uint64_t logical_size = 0;
  };

  struct Completion {
    Job job;
    DiscResult disc_result = DISC_OK;
    bool hashed = false;
    char hash[33] = {};
  };

  bool on_creator_thread() const noexcept;
  bool valid_runtime_services() const noexcept;
  bool valid_http_service() const noexcept;
  bool valid_persistent_service(const PersistentStorageService*) const noexcept;
  bool valid_secret_service(const SecretStorageService*) const noexcept;
  bool valid_ui_service() const noexcept;
  bool valid_ui_context(ModContext* context) const noexcept;
  bool valid_descriptor(const RaProviderDesc& descriptor) const noexcept;
  bool valid_disc_info(const DiscInfo& info) const noexcept;
  bool increment_provider_generation();
  bool invalidate_session();
  void cancel_worker();
  void join_completed_worker();
  void clear_presented_disc();
  bool clear_provider(bool shutdown_orchestrator = false);
  void invalidate_transports() noexcept;
  void force_blocked(BlockStage stage = BlockStage::ProviderConfiguration);
  void return_to_waiting();
  void block_hashing_disc();
  bool build_intent_identity(IntentStoreIdentity& out) const noexcept;
  bool reconcile_active_session(const SessionSnapshot&);
  bool poll_disc(DiscInfo& out_info, DiscResult& out_result) const;
  bool start_hash(const DiscInfo& info);
  bool force_usa_game();
  void consume_completion(const DiscInfo& current_info);
  bool matches_provider_hash(const char hash[33]) const;
  RaSessionState public_state(SessionState state) const noexcept;
  void run_job(Job job);
  bool register_login_panel();
  static ModResult build_login_panel(ModContext*, UiElementHandle, void*, ModError*);
  static ModResult update_login_panel(ModContext*, void*, ModError*);
  static void get_username(ModContext*, void*, UiControlValue*);
  static void get_password(ModContext*, void*, UiControlValue*);
  static void set_username(ModContext*, void*, const UiControlValue*);
  static void set_password(ModContext*, void*, const UiControlValue*);
  static void press_sign_in(ModContext*, void*);
  static bool sign_in_disabled(ModContext*, void*);
  void set_login_status(const char*);
  void set_session_status(SessionState);
  void log_session_state(SessionState) noexcept;
  void log_catalog_completion(const CatalogCompletionInfo&) noexcept;
  void write_log(LogLevel, const char*) noexcept;
  void consume_login_completion();
  void invalidate_login() noexcept;

  const std::thread::id creator_thread_;
  const HostService* const host_;
  const DiscService* const disc_;
  const HttpService* const http_;
  const PersistentStorageService* const persistent_;
  const SecretStorageService* const secret_;
  ModContext* const core_context_;
  const UiService* const ui_;
  const LogService* const log_;
  const PersistentStorageService* persistent_storage_ = nullptr;
  const SecretStorageService* secret_storage_ = nullptr;
  std::unique_ptr<FileStorage> fallback_storage_;
  SessionCore session_;
  mutable std::mutex completion_mutex_;
  std::optional<Completion> completion_;
  std::thread worker_;
  std::atomic<bool> cancelled_{false};
  std::atomic<bool> worker_completed_{false};
  bool accepting_posts_ = false;
  bool initialized_ = false;
  bool forced_blocked_ = false;
  BlockStage block_stage_ = BlockStage::ProviderConfiguration;
  std::uint64_t lifecycle_handle_ = 0;
  std::uint64_t next_handle_ = 1;
  std::uint64_t provider_generation_ = 0;
  std::uint64_t login_generation_ = 0;
  bool login_in_flight_ = false;
  char login_username_[AccountRecord::kUsernameMax + 1] = {};
  char login_password_[AccountRecord::kUsernameMax + 1] = {};
  char login_status_text_[64] = "Not signed in";
  UiElementHandle login_status_ = 0;
  char session_status_text_[128] = "RA session: Disabled";
  UiElementHandle session_status_ = 0;
  std::optional<LoginTransportCompletion> login_completion_;
  std::uint64_t accepted_login_generation_ = 0;
  std::unique_ptr<LoginTransport> login_transport_;
  std::optional<Provider> provider_;
  std::unique_ptr<AccountState> account_;
  std::unique_ptr<CatalogState> catalog_;
  std::unique_ptr<SessionOrchestrator> orchestrator_;
  std::unique_ptr<CatalogTransport> catalog_transport_;
  std::unique_ptr<StartSessionTransport> start_transport_;
  std::unique_ptr<IntentStore> intent_store_;
  std::unique_ptr<AwardScheduler> award_scheduler_;
  std::unique_ptr<PingScheduler> ping_scheduler_;
  std::optional<IntentStoreIdentity> intent_identity_;
  std::optional<std::uint64_t> intents_ready_generation_;
  std::uint64_t frame_counter_ = 0;
  std::optional<SessionState> last_logged_state_;
  std::uint64_t disc_generation_ = 0;
  std::uint64_t logical_size_ = 0;
  char disc_id_[7] = {};
  char game_hash_[33] = {};
};

}  // namespace dusk::ra::core
