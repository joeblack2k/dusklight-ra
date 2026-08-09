#include "ra/award_service.h"

#include "logical_disc.hpp"
#include "file_storage.hpp"
#include "mods/svc/disc.h"
#include "mods/svc/host.h"
#include "mods/svc/http.h"
#include "mods/svc/ui.h"
#include "account_secret_storage_fake.h"
#include "catalog_persistent_storage_fake.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

extern "C" {
#include "rc_consoles.h"
}

#define private public
#include "runtime_core.hpp"
#undef private

struct MappingSpec {
  std::uint32_t achievement_id;
  const char* revision;
  const char* detector_id;
  const char* evidence;
  int state_bit;
  bool live_ready;
};
#include "../mods/tp_gz2e01_ra/src/mapping_registry.inc"

extern "C" {
int award_service_c_testmod_call(const RaAwardService*, ModContext*, const RaProviderDesc*,
    uint64_t*, RaProviderState*);
}

extern "C" ModContext* mod_ctx;
extern "C" const ModManifest* mod_get_manifest(void);
extern "C" ModResult mod_initialize(ModError*);
extern "C" ModResult mod_update(ModError*);
extern "C" ModResult mod_shutdown(ModError*);

namespace {

using dusk::ra::core::RuntimeCore;
using dusk::ra::core::AccountRecord;
using dusk::ra::core::AccountView;
using dusk::ra::core::AccountStateResult;
using dusk::ra::core::DurableIntent;
using dusk::ra::core::IntentStoreResult;
using dusk::ra::core::IntentStoreView;
using dusk::ra::core::IntentStore;
using dusk::ra::core::DurableIntentState;
using dusk::ra::core::MappingDefinitionStatus;
using dusk::ra::core::SessionState;
using dusk::ra::core::FileStorage;

int failures = 0;

void check(bool value, const char* expression, int line) {
  if (!value) {
    std::cerr << "check failed at line " << line << ": " << expression << '\n';
    ++failures;
  }
}

#define CHECK(value) check((value), #value, __LINE__)

alignas(std::max_align_t) std::array<unsigned char, 8> core_storage{};
alignas(std::max_align_t) std::array<unsigned char, 8> provider_storage{};
alignas(std::max_align_t) std::array<unsigned char, 8> other_storage{};
ModContext* const core_context = reinterpret_cast<ModContext*>(core_storage.data());
ModContext* const provider_context = reinterpret_cast<ModContext*>(provider_storage.data());
ModContext* const other_context = reinterpret_cast<ModContext*>(other_storage.data());

struct FakeDisc {
  std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(0x5000);
  DiscInfo info = DISC_INFO_INIT;
  DiscResult info_result = DISC_OK;
  DiscResult read_result = DISC_OK;
  std::uint64_t expected_generation = 0;
  std::thread::id creator_thread;
  std::atomic<bool> saw_worker_read{false};
  std::atomic<unsigned int> read_count{0};
  bool swap_after_final_read = false;
  bool block_reads = false;
  bool read_entered = false;
  bool release_reads = false;
  std::mutex mutex;
  std::condition_variable changed;

  FakeDisc() { reset(); }

  void reset() {
    std::fill(bytes.begin(), bytes.end(), 0);
    std::memcpy(bytes.data(), "TEST01", 6);
    bytes[0x1c] = 0xC2;
    bytes[0x1d] = 0x33;
    bytes[0x1e] = 0x9F;
    bytes[0x1f] = 0x3D;
    write_be32(0x420, 0x3000);
    write_be32(0x3000, 0x4000);
    write_be32(0x3090, 23);
    for (std::size_t index = 0; index < 23; ++index)
      bytes[0x4000 + index] = static_cast<std::uint8_t>(index * 17 + 3);
    info = DISC_INFO_INIT;
    std::memcpy(info.game_id, "TEST01", 7);
    info.logical_size = bytes.size();
    info.generation = 11;
    info_result = DISC_OK;
    read_result = DISC_OK;
    expected_generation = 0;
    saw_worker_read.store(false);
    read_count.store(0);
    swap_after_final_read = false;
    block_reads = false;
    read_entered = false;
    release_reads = false;
  }

  void write_be32(std::size_t offset, std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value >> 24);
    bytes[offset + 1] = static_cast<std::uint8_t>(value >> 16);
    bytes[offset + 2] = static_cast<std::uint8_t>(value >> 8);
    bytes[offset + 3] = static_cast<std::uint8_t>(value);
  }

  static DiscResult get_info(ModContext*, DiscInfo* out) {
    FakeDisc& disc = instance();
    if (!out || out->struct_size < sizeof(DiscInfo)) return DISC_INVALID_ARGUMENT;
    if (disc.info_result != DISC_OK) return disc.info_result;
    *out = disc.info;
    return DISC_OK;
  }

  static DiscResult read_at(
      ModContext*, std::uint64_t generation, std::uint64_t offset, void* buffer, std::size_t size) {
    FakeDisc& disc = instance();
    disc.expected_generation = generation;
    disc.read_count.fetch_add(1);
    if (std::this_thread::get_id() != disc.creator_thread) disc.saw_worker_read.store(true);
    if (generation != disc.info.generation) return DISC_GENERATION_CHANGED;
    if (disc.read_result != DISC_OK) return disc.read_result;
    if ((size != 0 && !buffer) || offset > disc.info.logical_size ||
        size > disc.info.logical_size - offset)
      return DISC_OUT_OF_RANGE;
    {
      std::unique_lock<std::mutex> lock(disc.mutex);
      if (disc.block_reads) {
        disc.read_entered = true;
        disc.changed.notify_all();
        disc.changed.wait(lock, [&disc] { return disc.release_reads; });
      }
    }
    if (size) std::memcpy(buffer, disc.bytes.data() + offset, size);
    if (disc.swap_after_final_read && offset == 0x4000) ++disc.info.generation;
    return DISC_OK;
  }

  static FakeDisc& instance() {
    static FakeDisc disc;
    return disc;
  }
};

struct FakeHost {
  std::uint64_t watcher_handle = 77;
  ModLifecycleFn watcher = nullptr;
  void* watcher_data = nullptr;
  bool provider_identity = true;

  static const char* mod_id(ModContext* context) {
    if (context == provider_context) return instance().provider_identity ? "synthetic.provider" : "";
    if (context == other_context) return "other.provider";
    return "runtime.core";
  }

  static const char* mod_version(ModContext* context) {
    if (context == provider_context) return instance().provider_identity ? "1.0" : "";
    if (context == other_context) return "1.0";
    return "0.1.0";
  }

  static ModResult watch(
      ModContext*, ModLifecycleFn callback, void* data, std::uint64_t* out_handle) {
    if (!callback || !out_handle) return MOD_INVALID_ARGUMENT;
    instance().watcher = callback;
    instance().watcher_data = data;
    *out_handle = instance().watcher_handle;
    return MOD_OK;
  }

  static ModResult unwatch(ModContext*, std::uint64_t handle) {
    if (handle != instance().watcher_handle) return MOD_INVALID_ARGUMENT;
    instance().watcher = nullptr;
    instance().watcher_data = nullptr;
    return MOD_OK;
  }

  static FakeHost& instance() {
    static FakeHost host;
    return host;
  }
};

struct FakeHttp {
  struct Pending {
    HttpRequestHandle handle{};
    HttpCompletionFn callback = nullptr;
    void* user_data = nullptr;
    std::string url;
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
    std::uint32_t timeout = 0;
    std::uint32_t limit = 0;
    bool canceled = false;
  };
  std::vector<Pending> pending;
  std::uint64_t next_handle = 1;
  ModContext* owner = nullptr;

  static ModResult begin(ModContext* context, const HttpRequestDesc* desc,
                         HttpCompletionFn callback, void* user_data,
                         HttpRequestHandle* out) {
    auto& fake = instance();
    if (context != instance().owner || !desc || !callback || !out || desc->struct_size < sizeof(*desc) ||
        !desc->url || !desc->body || desc->method != HTTP_METHOD_POST) return MOD_INVALID_ARGUMENT;
    Pending request;
    request.handle = {fake.next_handle++};
    request.callback = callback;
    request.user_data = user_data;
    request.url.assign(desc->url, desc->url_size);
    request.body.assign(reinterpret_cast<const char*>(desc->body), desc->body_size);
    for (std::size_t i = 0; i < desc->header_count; ++i)
      request.headers.emplace_back(
          std::string(desc->headers[i].name, desc->headers[i].name_size),
          std::string(desc->headers[i].value, desc->headers[i].value_size));
    request.timeout = desc->timeout_ms;
    request.limit = desc->max_response_size;
    fake.pending.push_back(std::move(request));
    *out = fake.pending.back().handle;
    return MOD_OK;
  }

  static ModResult cancel(ModContext* context, HttpRequestHandle handle) {
    auto& fake = instance();
    if (context != fake.owner) return MOD_INVALID_ARGUMENT;
    for (auto& request : fake.pending) {
      if (request.handle.value == handle.value) {
        request.canceled = true;
        return MOD_OK;
      }
    }
    return MOD_INVALID_ARGUMENT;
  }

  static FakeHttp& instance() {
    static FakeHttp fake;
    return fake;
  }

  void reset() { pending.clear(); next_handle = 1; owner = core_context; }

  void deliver(std::size_t index, HttpResult result, std::uint32_t status,
               const std::string& body) {
    CHECK(index < pending.size());
    if (index >= pending.size()) return;
    Pending request = pending[index];
    HttpResponseView response{sizeof(HttpResponseView), result, status,
                              nullptr, 0, nullptr, 0};
    if (!body.empty()) {
      response.body = reinterpret_cast<const std::uint8_t*>(body.data());
      response.body_size = body.size();
    }
    request.callback(owner, request.handle, &response, request.user_data);
  }
};

HostService host_service{
    SERVICE_HEADER(HostService, HOST_SERVICE_MAJOR, HOST_SERVICE_MINOR),
    nullptr,
    nullptr,
    0,
    nullptr,
    nullptr,
    nullptr,
    FakeHost::mod_id,
    nullptr,
    FakeHost::mod_version,
    nullptr,
    FakeHost::watch,
    FakeHost::unwatch,
};

DiscService disc_service{
    SERVICE_HEADER(DiscService, DISC_SERVICE_MAJOR, DISC_SERVICE_MINOR),
    FakeDisc::get_info,
    FakeDisc::read_at,
};

AccountSecretStorageFake secret_fake;
CatalogPersistentStorageFake persistent_fake;
HttpService http_service{
    SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
    FakeHttp::begin,
    FakeHttp::cancel,
};

std::string file_storage_test_dir;

const char* file_storage_mod_dir(ModContext*) {
  return file_storage_test_dir.c_str();
}

struct FakeUi {
  UiService service{};
  UiModsPanelDesc panel{};
  std::vector<UiControlDesc> controls;
  std::string text;
  std::vector<std::string> texts;
  std::string status;
  std::vector<UiElementHandle> handles;
  unsigned register_count = 0;
  ModResult register_result = MOD_OK;
  ModResult add_result = MOD_OK;
  ModResult text_result = MOD_OK;
  ModResult set_text_result = MOD_OK;
  UiElementHandle next_handle = 10;
  unsigned set_text_calls = 0;
  unsigned add_text_calls = 0;
  unsigned fail_text_call = 0;

  FakeUi() { reset(); }
  static FakeUi& instance() { static FakeUi fake; return fake; }
  static ModResult register_panel(ModContext*, const UiModsPanelDesc* value) {
    auto& fake = instance();
    ++fake.register_count;
    if (value) fake.panel = *value;
    return fake.register_result;
  }
  static ModResult add_text(ModContext*, UiElementHandle, const char* value,
                            UiElementHandle* out) {
    auto& fake = instance();
    ++fake.add_text_calls;
    if (value) fake.text = value;
    fake.texts.emplace_back(value ? value : "");
    if (out) *out = fake.next_handle++;
    fake.handles.push_back(out ? fake.next_handle - 1 : 0);
    return fake.fail_text_call == fake.add_text_calls ? MOD_ERROR : fake.text_result;
  }
  static ModResult add_rml(ModContext* context, UiElementHandle pane, const char* value,
                           UiElementHandle* out) {
    return add_text(context, pane, value, out);
  }
  static ModResult add_control(ModContext*, UiElementHandle, const UiControlDesc* value,
                               UiElementHandle* out) {
    auto& fake = instance();
    if (value) fake.controls.push_back(*value);
    if (out) *out = fake.next_handle++;
    fake.handles.push_back(out ? fake.next_handle - 1 : 0);
    return fake.add_result;
  }
  static ModResult set_text(ModContext*, UiElementHandle, const char* value) {
    auto& fake = instance();
    ++fake.set_text_calls;
    fake.status = value ? value : "";
    return fake.set_text_result;
  }
  static ModResult set_rml(ModContext* context, UiElementHandle element, const char* value) {
    return set_text(context, element, value);
  }
  void reset() {
    panel = UI_MODS_PANEL_DESC_INIT;
    controls.clear();
    text.clear();
    texts.clear();
    status.clear();
    handles.clear();
    register_count = 0;
    register_result = add_result = text_result = set_text_result = MOD_OK;
    next_handle = 10;
    set_text_calls = 0;
    add_text_calls = 0;
    fail_text_call = 0;
    service = {SERVICE_HEADER(UiService, UI_SERVICE_MAJOR, UI_SERVICE_MINOR),
               register_panel, nullptr, add_text, add_rml, nullptr, add_control, set_text,
               set_rml, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
               nullptr, nullptr, nullptr};
  }
  ModResult build(ModContext* context, UiElementHandle pane) {
    ModError error = MOD_ERROR_INIT;
    return panel.build ? panel.build(context, pane, panel.user_data, &error) : MOD_ERROR;
  }
  ModResult update(ModContext* context) {
    ModError error = MOD_ERROR_INIT;
    return panel.update ? panel.update(context, panel.user_data, &error) : MOD_ERROR;
  }
};

UiService& ui_service = FakeUi::instance().service;
const RaAwardService* award_service() {
  const ModManifest* manifest = mod_get_manifest();
  CHECK(manifest != nullptr);
  CHECK(manifest->import_count == 7);
  CHECK(manifest->export_count == 1);
  CHECK(manifest->imports[0].major_version == HOST_SERVICE_MAJOR);
  CHECK(manifest->imports[1].major_version == DISC_SERVICE_MAJOR);
  CHECK(manifest->imports[2].major_version == HTTP_SERVICE_MAJOR);
  CHECK(manifest->imports[3].major_version == PERSISTENT_STORAGE_SERVICE_MAJOR);
  CHECK(manifest->imports[4].major_version == SECRET_STORAGE_SERVICE_MAJOR);
  CHECK(manifest->imports[2].min_minor_version == 0);
  CHECK(manifest->imports[5].major_version == UI_SERVICE_MAJOR);
  CHECK(manifest->imports[5].min_minor_version == 0);
  CHECK((manifest->imports[1].flags & SERVICE_IMPORT_OPTIONAL) != 0);
  CHECK((manifest->imports[2].flags & SERVICE_IMPORT_OPTIONAL) != 0);
  CHECK((manifest->imports[3].flags & SERVICE_IMPORT_OPTIONAL) != 0);
  CHECK((manifest->imports[4].flags & SERVICE_IMPORT_OPTIONAL) != 0);
  CHECK((manifest->imports[5].flags & SERVICE_IMPORT_OPTIONAL) != 0);
  CHECK((manifest->imports[6].flags & SERVICE_IMPORT_OPTIONAL) != 0);
  CHECK(std::strcmp(manifest->imports[0].service_id, HOST_SERVICE_ID) == 0);
  CHECK(std::strcmp(manifest->imports[1].service_id, DISC_SERVICE_ID) == 0);
  CHECK(std::strcmp(manifest->imports[2].service_id, HTTP_SERVICE_ID) == 0);
  CHECK(std::strcmp(manifest->imports[3].service_id, PERSISTENT_STORAGE_SERVICE_ID) == 0);
  CHECK(std::strcmp(manifest->imports[4].service_id, SECRET_STORAGE_SERVICE_ID) == 0);
  CHECK(std::strcmp(manifest->imports[5].service_id, UI_SERVICE_ID) == 0);
  CHECK(std::strcmp(manifest->imports[6].service_id, LOG_SERVICE_ID) == 0);
  CHECK(std::strcmp(manifest->exports[0].service_id, RA_AWARD_SERVICE_ID) == 0);
  CHECK(manifest->exports[0].major_version == RA_AWARD_SERVICE_MAJOR);
  CHECK(manifest->exports[0].minor_version == RA_AWARD_SERVICE_MINOR);
  for (std::size_t index = 0; index < manifest->import_count; ++index) {
    if (std::strcmp(manifest->imports[index].service_id, HOST_SERVICE_ID) == 0)
      *static_cast<const HostService**>(manifest->imports[index].slot) = &host_service;
    if (std::strcmp(manifest->imports[index].service_id, DISC_SERVICE_ID) == 0)
      *static_cast<const DiscService**>(manifest->imports[index].slot) = &disc_service;
    if (std::strcmp(manifest->imports[index].service_id, HTTP_SERVICE_ID) == 0)
      *static_cast<const HttpService**>(manifest->imports[index].slot) = &http_service;
    if (std::strcmp(manifest->imports[index].service_id, PERSISTENT_STORAGE_SERVICE_ID) == 0)
      *static_cast<const PersistentStorageService**>(manifest->imports[index].slot) =
          &persistent_fake.service;
    if (std::strcmp(manifest->imports[index].service_id, SECRET_STORAGE_SERVICE_ID) == 0)
      *static_cast<const SecretStorageService**>(manifest->imports[index].slot) =
          &secret_fake.service;
    if (std::strcmp(manifest->imports[index].service_id, UI_SERVICE_ID) == 0)
      *static_cast<const UiService**>(manifest->imports[index].slot) = &ui_service;
  }
  return static_cast<const RaAwardService*>(manifest->exports[0].service);
}

void initialize(const RaAwardService*& service) {
  FakeDisc::instance().reset();
  FakeDisc::instance().creator_thread = std::this_thread::get_id();
  FakeHost::instance().provider_identity = true;
  account_secret_storage_fake_init(&secret_fake, core_context);
  CHECK(catalog_persistent_storage_fake_init(&persistent_fake, core_context));
  FakeHttp::instance().reset();
  mod_ctx = core_context;
  service = award_service();
  CHECK(service != nullptr);
  CHECK(service->header.struct_size == sizeof(RaAwardService));
  CHECK(service->register_provider != nullptr);
  CHECK(service->unregister_provider != nullptr);
  CHECK(service->get_state != nullptr);
  CHECK(service->submit_fact != nullptr);
  CHECK(SERVICE_HAS(service, RaAwardService, submit_fact));
  struct V1Service {
    ServiceHeader header;
    decltype(((RaAwardService*)0)->register_provider) register_provider;
    decltype(((RaAwardService*)0)->unregister_provider) unregister_provider;
    decltype(((RaAwardService*)0)->get_state) get_state;
  };
  V1Service v1_service{};
  v1_service.header.struct_size = RA_AWARD_SERVICE_V1_SIZE;
  CHECK(!SERVICE_HAS(reinterpret_cast<const RaAwardService*>(&v1_service),
                     RaAwardService, submit_fact));
  ModError error = MOD_ERROR_INIT;
  CHECK(mod_initialize(&error) == MOD_OK);
}

void shutdown() {
  ModError error = MOD_ERROR_INIT;
  CHECK(mod_shutdown(&error) == MOD_OK);
  account_secret_storage_fake_destroy(&secret_fake);
  catalog_persistent_storage_fake_destroy(&persistent_fake);
}

std::array<char, 33> synthetic_hash() {
  FakeDisc& disc = FakeDisc::instance();
  std::array<char, 33> hash{};
  dusk::ra::disc::LogicalDiscView view{&disc, disc.info.logical_size,
      [](void* context, std::uint64_t offset, std::uint8_t* out, std::size_t size) {
        FakeDisc& value = *static_cast<FakeDisc*>(context);
        if (offset > value.bytes.size() || size > value.bytes.size() - offset) return false;
        std::memcpy(out, value.bytes.data() + offset, size);
        return true;
      }};
  CHECK(dusk::ra::disc::hash_gamecube(view, hash.data()));
  return hash;
}

RaProviderDesc descriptor(const char* const* hashes, std::size_t count) {
  static const RaMappingDefinition mapping = {sizeof(RaMappingDefinition), 1u, {0}};
  RaProviderDesc value = RA_PROVIDER_DESC_INIT;
  value.game_id = 3934;
  value.console_id = RC_CONSOLE_GAMECUBE;
  value.allowed_hashes = hashes;
  value.allowed_hash_count = count;
  value.mappings = &mapping;
  value.mapping_count = 1;
  return value;
}

bool wait_for_terminal(const RaAwardService* service, std::uint64_t handle, RaSessionState expected) {
  for (unsigned int index = 0; index < 300; ++index) {
    CHECK(mod_update(nullptr) == MOD_OK);
    RaProviderState state = RA_PROVIDER_STATE_INIT;
    if (service->get_state(provider_context, handle, &state) == MOD_OK &&
        state.session_state == expected)
      return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

bool wait_for_worker_completion(RuntimeCore& runtime) {
  for (unsigned int index = 0; index < 300; ++index) {
    if (runtime.worker_completed_.load(std::memory_order_acquire)) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

bool wait_for_blocked_read() {
  FakeDisc& disc = FakeDisc::instance();
  std::unique_lock<std::mutex> lock(disc.mutex);
  return disc.changed.wait_for(lock, std::chrono::seconds(1), [&disc] { return disc.read_entered; });
}

void release_blocked_read() {
  FakeDisc& disc = FakeDisc::instance();
  std::lock_guard<std::mutex> lock(disc.mutex);
  disc.release_reads = true;
  disc.changed.notify_all();
}

RaProviderState direct_state(RuntimeCore& runtime, std::uint64_t handle) {
  RaProviderState state = RA_PROVIDER_STATE_INIT;
  CHECK(runtime.get_state(provider_context, handle, &state) == MOD_OK);
  return state;
}

void prepare_direct_runtime() {
  FakeDisc::instance().reset();
  FakeDisc::instance().creator_thread = std::this_thread::get_id();
  FakeHost::instance().provider_identity = true;
}

bool activate_via_runtime_update(RuntimeCore& runtime, std::vector<std::uint32_t> unlocks) {
  AccountRecord account;
  std::memcpy(account.username.data(), "user", 4);
  std::memcpy(account.display_name.data(), "User", 4);
  std::memcpy(account.token.data(), "synthetic-token", 15);
  account.username_size = 4;
  account.display_name_size = 4;
  account.token_size = 15;
  if (runtime.account_->store(std::move(account)) != AccountStateResult::Ok) return false;

  if (runtime.game_hash_[0] == '\0') {
    const auto hash = synthetic_hash();
    std::memcpy(runtime.game_hash_, hash.data(), hash.size());
  }
  if (runtime.disc_generation_ == 0) {
    runtime.disc_generation_ = FakeDisc::instance().info.generation;
    runtime.logical_size_ = FakeDisc::instance().info.logical_size;
    std::memcpy(runtime.disc_id_, FakeDisc::instance().info.game_id, sizeof(runtime.disc_id_));
  }
  runtime.session_.state_ = SessionState::FetchingCatalog;
  runtime.game_hash_[32] = '\0';
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->catalog_source_ = dusk::ra::core::CatalogSource::Fresh;
  }
  AccountView account_view;
  if (runtime.account_->view(&account_view) != AccountStateResult::Ok) return false;
  const dusk::ra::core::protocol::AccountView start_account{
      std::string_view(reinterpret_cast<const char*>(account_view.username),
                       account_view.username_size),
      std::string_view(reinterpret_cast<const char*>(account_view.token), account_view.token_size)};
  const dusk::ra::core::protocol::GameView game{3934, runtime.game_hash_};
  auto epoch = runtime.session_.begin_start_session(start_account, game);
  if (!epoch) return false;
  std::string response = "{\"Success\":true,\"Unlocks\":[";
  for (std::size_t index = 0; index < unlocks.size(); ++index) {
    if (index != 0) response += ',';
    response += "{\"ID\":" + std::to_string(unlocks[index]) + ",\"When\":1}";
  }
  response += "],\"HardcoreUnlocks\":[]}";
  runtime.session_.post_start_session_completion(epoch->generation, 200, response);
  return runtime.update() == MOD_OK &&
         runtime.session_.snapshot().state == SessionState::Active;
}

void test_abi_and_validation() {
  std::cerr << "running ABI, manifest, and validation\n";
  static_assert(sizeof(RaSessionState) == sizeof(int));
  CHECK(RA_SESSION_DISABLED == 0);
  CHECK(RA_SESSION_SHUTTING_DOWN == 11);
  const RaAwardService* service = nullptr;
  initialize(service);
  const char* hashes[] = {"0d02d0c796d09d6df9109ffba0dca877"};
  RaProviderDesc valid = descriptor(hashes, 1);

  RaProviderState small{};
  small.struct_size = sizeof(small) - 1;
  const RaProviderState small_before = small;
  CHECK(service->get_state(provider_context, 1, &small) == MOD_INVALID_ARGUMENT);
  CHECK(std::memcmp(&small, &small_before, sizeof(small)) == 0);

  RaProviderState cleared{};
  std::memset(&cleared, 0xa5, sizeof(cleared));
  cleared.struct_size = sizeof(cleared);
  CHECK(service->get_state(provider_context, 0, &cleared) == MOD_INVALID_ARGUMENT);
  CHECK(cleared.struct_size == sizeof(cleared));
  CHECK(cleared.game_id == 0);
  CHECK(cleared.disc_id[0] == '\0');
  CHECK(cleared.game_hash[0] == '\0');

  std::uint64_t handle = 99;
  CHECK(service->register_provider(provider_context, &valid, nullptr) == MOD_INVALID_ARGUMENT);
  CHECK(service->register_provider(nullptr, &valid, &handle) == MOD_INVALID_ARGUMENT);
  CHECK(handle == 0);
  RaProviderDesc small_desc = valid;
  small_desc.struct_size = RA_PROVIDER_DESC_V1_SIZE - 1;
  CHECK(service->register_provider(provider_context, &small_desc, &handle) == MOD_INVALID_ARGUMENT);
  RaProviderDesc zero_game = valid;
  zero_game.game_id = 0;
  CHECK(service->register_provider(provider_context, &zero_game, &handle) == MOD_INVALID_ARGUMENT);
  RaProviderDesc wrong_game = valid;
  wrong_game.game_id = 3935;
  CHECK(service->register_provider(provider_context, &wrong_game, &handle) == MOD_INVALID_ARGUMENT);
  RaProviderDesc zero_console = valid;
  zero_console.console_id = 0;
  CHECK(service->register_provider(provider_context, &zero_console, &handle) == MOD_INVALID_ARGUMENT);
  RaProviderDesc wrong_console = valid;
  wrong_console.console_id = 17;
  CHECK(service->register_provider(provider_context, &wrong_console, &handle) == MOD_UNSUPPORTED);
  RaProviderDesc empty_hashes = valid;
  empty_hashes.allowed_hash_count = 0;
  empty_hashes.allowed_hashes = nullptr;
  CHECK(service->register_provider(provider_context, &empty_hashes, &handle) == MOD_OK);
  CHECK(service->unregister_provider(provider_context, handle) == MOD_OK);
  RaProviderDesc too_many = valid;
  too_many.allowed_hash_count = 17;
  CHECK(service->register_provider(provider_context, &too_many, &handle) == MOD_INVALID_ARGUMENT);
  RaProviderDesc null_hashes = valid;
  null_hashes.allowed_hashes = nullptr;
  null_hashes.allowed_hash_count = 0;
  CHECK(service->register_provider(provider_context, &null_hashes, &handle) == MOD_OK);
  CHECK(service->unregister_provider(provider_context, handle) == MOD_OK);
  const char* null_hash[] = {nullptr};
  RaProviderDesc null_hash_desc = descriptor(null_hash, 1);
  CHECK(service->register_provider(provider_context, &null_hash_desc, &handle) == MOD_INVALID_ARGUMENT);
  const char* malformed[] = {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
  RaProviderDesc malformed_desc = descriptor(malformed, 1);
  CHECK(service->register_provider(provider_context, &malformed_desc, &handle) == MOD_INVALID_ARGUMENT);
  const char* too_long[] = {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
  RaProviderDesc too_long_desc = descriptor(too_long, 1);
  CHECK(service->register_provider(provider_context, &too_long_desc, &handle) == MOD_INVALID_ARGUMENT);
  const char* upper[] = {"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"};
  RaProviderDesc upper_desc = descriptor(upper, 1);
  CHECK(service->register_provider(provider_context, &upper_desc, &handle) == MOD_INVALID_ARGUMENT);
  const char* non_hex[] = {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaag"};
  RaProviderDesc non_hex_desc = descriptor(non_hex, 1);
  CHECK(service->register_provider(provider_context, &non_hex_desc, &handle) == MOD_INVALID_ARGUMENT);
  FakeHost::instance().provider_identity = false;
  CHECK(service->register_provider(provider_context, &valid, &handle) == MOD_INVALID_ARGUMENT);
  FakeHost::instance().provider_identity = true;

  CHECK(service->register_provider(provider_context, &valid, &handle) == MOD_OK);
  CHECK(handle != 0);
  std::uint64_t duplicate_handle = 99;
  CHECK(service->register_provider(provider_context, &valid, &duplicate_handle) == MOD_CONFLICT);
  CHECK(duplicate_handle == 0);
  CHECK(service->get_state(other_context, handle, &cleared) == MOD_INVALID_ARGUMENT);
  CHECK(service->unregister_provider(other_context, handle) == MOD_INVALID_ARGUMENT);
  std::thread wrong_thread([&] {
    std::uint64_t worker_handle = 0;
    CHECK(service->register_provider(other_context, &valid, &worker_handle) == MOD_UNAVAILABLE);
    CHECK(service->unregister_provider(provider_context, handle) == MOD_UNAVAILABLE);
    CHECK(service->get_state(provider_context, handle, &cleared) == MOD_UNAVAILABLE);
  });
  wrong_thread.join();
  CHECK(service->unregister_provider(provider_context, handle) == MOD_OK);

  const char* revisions[] = {"m5b.1"};
  const std::uint32_t flags[] = {RA_MAPPING_LIVE_READY};
  RaProviderDesc live = valid;
  live.mapping_revisions = revisions;
  live.mapping_flags = flags;
  CHECK(service->register_provider(provider_context, &live, &handle) == MOD_OK);
  RaFactSubmission malformed_fact = RA_FACT_SUBMISSION_INIT;
  malformed_fact.achievement_id = 1;
  std::fill(std::begin(malformed_fact.fact_fingerprint),
            std::end(malformed_fact.fact_fingerprint), 1);
  malformed_fact.occurred_at_unix_ms = 1;
  malformed_fact.monotonic_sequence = 1;
  malformed_fact.evidence = reinterpret_cast<const std::uint8_t*>(UINTPTR_MAX);
  malformed_fact.evidence_size = 1;
  CHECK(service->submit_fact(other_context, handle, &malformed_fact) == MOD_INVALID_ARGUMENT);
  std::thread submit_worker([&] {
    CHECK(service->submit_fact(provider_context, handle, &malformed_fact) == MOD_UNAVAILABLE);
  });
  submit_worker.join();
  CHECK(service->submit_fact(provider_context, handle, &malformed_fact) == MOD_UNAVAILABLE);
  CHECK(service->unregister_provider(provider_context, handle) == MOD_OK);

  RaMappingDefinition old_mappings[2] = {
      {sizeof(RaMappingDefinition), 41u, {1}},
      {sizeof(RaMappingDefinition), 42u, {2}},
  };
  struct OldProviderDesc {
    uint32_t struct_size;
    uint32_t game_id;
    uint32_t console_id;
    const char* const* allowed_hashes;
    size_t allowed_hash_count;
    const RaMappingDefinition* mappings;
    size_t mapping_count;
  } old = {RA_PROVIDER_DESC_V1_SIZE, 3934u, RC_CONSOLE_GAMECUBE, hashes, 1,
           old_mappings, 2};
  CHECK(service->register_provider(provider_context, reinterpret_cast<const RaProviderDesc*>(&old),
                                   &handle) == MOD_OK);
  CHECK(handle != 0);
  CHECK(service->unregister_provider(provider_context, handle) == MOD_OK);

  RaProviderState c_state = RA_PROVIDER_STATE_INIT;
  std::uint64_t c_handle = 0;
  CHECK(award_service_c_testmod_call(service, provider_context, &valid, &c_handle, &c_state) == 1);
  CHECK(c_handle != 0);
  shutdown();
}

void test_hash_runtime() {
  std::cerr << "running worker hashing and completion validation\n";
  const RaAwardService* service = nullptr;
  initialize(service);
  const auto hash = synthetic_hash();
  const char* hashes[] = {hash.data()};
  const char* nonmatching[] = {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
  std::uint64_t handle = 0;
  RaProviderDesc matching = descriptor(hashes, 1);
  CHECK(service->register_provider(provider_context, &matching, &handle) == MOD_OK);
  RaProviderState state = RA_PROVIDER_STATE_INIT;
  CHECK(service->get_state(provider_context, handle, &state) == MOD_OK);
  CHECK(state.session_generation == 1);
  CHECK(state.provider_generation == 1);
  CHECK(wait_for_terminal(service, handle, RA_SESSION_BLOCKED));
  CHECK(service->get_state(provider_context, handle, &state) == MOD_OK);
  CHECK(state.game_hash[0] == '\0');
  CHECK(FakeDisc::instance().saw_worker_read.load());
  CHECK(state.disc_generation == 0);

  ++FakeDisc::instance().info.generation;
  CHECK(mod_update(nullptr) == MOD_OK);
  CHECK(service->get_state(provider_context, handle, &state) == MOD_OK);
  CHECK(state.session_state == RA_SESSION_BLOCKED);
  CHECK(service->unregister_provider(provider_context, handle) == MOD_OK);
  shutdown();
}

void test_disc_results_and_lifecycle() {
  std::cerr << "running disc failures, stale work, and lifecycle detach\n";
  const RaAwardService* service = nullptr;
  initialize(service);
  const auto hash = synthetic_hash();
  const char* hashes[] = {hash.data()};
  std::uint64_t handle = 0;
  RaProviderDesc matching = descriptor(hashes, 1);
  CHECK(service->register_provider(provider_context, &matching, &handle) == MOD_OK);

  FakeDisc::instance().read_result = DISC_GENERATION_CHANGED;
  CHECK(mod_update(nullptr) == MOD_OK);
  CHECK(wait_for_terminal(service, handle, RA_SESSION_WAITING_FOR_DISC));
  FakeDisc::instance().read_result = DISC_UNAVAILABLE;
  CHECK(mod_update(nullptr) == MOD_OK);
  CHECK(wait_for_terminal(service, handle, RA_SESSION_WAITING_FOR_DISC));
  FakeDisc::instance().read_result = DISC_IO_ERROR;
  CHECK(mod_update(nullptr) == MOD_OK);
  CHECK(wait_for_terminal(service, handle, RA_SESSION_BLOCKED));
  RaProviderState state = RA_PROVIDER_STATE_INIT;
  CHECK(service->get_state(provider_context, handle, &state) == MOD_OK);
  CHECK(state.game_hash[0] == '\0');
  CHECK(service->unregister_provider(provider_context, handle) == MOD_OK);

  FakeDisc::instance().reset();
  const auto fresh_hash = synthetic_hash();
  const char* fresh_hashes[] = {fresh_hash.data()};
  RaProviderDesc fresh = descriptor(fresh_hashes, 1);
  CHECK(service->register_provider(provider_context, &fresh, &handle) == MOD_OK);
  FakeDisc::instance().swap_after_final_read = true;
  CHECK(wait_for_terminal(service, handle, RA_SESSION_WAITING_FOR_DISC));
  FakeDisc::instance().swap_after_final_read = false;
  CHECK(wait_for_terminal(service, handle, RA_SESSION_BLOCKED));

  CHECK(FakeHost::instance().watcher != nullptr);
  FakeHost::instance().watcher(
      core_context, provider_context, "synthetic.provider", MOD_LIFECYCLE_DETACHED,
      FakeHost::instance().watcher_data);
  CHECK(service->get_state(provider_context, handle, &state) == MOD_INVALID_ARGUMENT);
  shutdown();
}

void test_generation_and_lifecycle() {
  std::cerr << "running generation and lifecycle validation\n";
  prepare_direct_runtime();
  RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(direct.initialize() == MOD_OK);
  const auto hash = synthetic_hash();
  const char* hashes[] = {hash.data()};
  RaProviderDesc matching = descriptor(hashes, 1);
  std::uint64_t first_handle = 0;
  CHECK(direct.register_provider(provider_context, &matching, &first_handle) == MOD_OK);
  RaProviderState state = direct_state(direct, first_handle);
  CHECK(state.session_generation == 1);
  CHECK(state.provider_generation == 1);

  CHECK(direct.update() == MOD_OK);
  state = direct_state(direct, first_handle);
  CHECK(state.session_state == RA_SESSION_HASHING_DISC);
  CHECK(state.disc_generation == FakeDisc::instance().info.generation);

  CHECK(direct.unregister_provider(provider_context, first_handle) == MOD_OK);
  CHECK(direct.provider_generation_ == 2);
  CHECK(direct.session_.snapshot().generation == 2);
  std::uint64_t second_handle = 0;
  CHECK(direct.register_provider(provider_context, &matching, &second_handle) == MOD_OK);
  CHECK(second_handle != 0);
  CHECK(second_handle != first_handle);
  state = direct_state(direct, second_handle);
  CHECK(state.session_generation == 3);
  CHECK(state.provider_generation == 3);

  direct.on_lifecycle(
      core_context, provider_context, MOD_LIFECYCLE_DETACHED);
  CHECK(!direct.provider_.has_value());
  CHECK(direct.provider_generation_ == 4);
  CHECK(direct.session_.snapshot().generation != 0);
  CHECK(direct.get_state(provider_context, second_handle, &state) == MOD_INVALID_ARGUMENT);
  CHECK(direct.shutdown() == MOD_OK);
}

void test_active_disc_state_polling() {
  std::cerr << "running active-disc polling in authentication and blocked states\n";
  prepare_direct_runtime();
  RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service,
                     &secret_fake.service, core_context);
  CHECK(direct.initialize() == MOD_OK);
  const auto hash = synthetic_hash();
  const char* hashes[] = {hash.data()};
  auto matching = descriptor(hashes, 1);
  std::uint64_t handle = 0;
  CHECK(direct.register_provider(provider_context, &matching, &handle) == MOD_OK);
  CHECK(direct.update() == MOD_OK);
  CHECK(wait_for_worker_completion(direct));
  direct.join_completed_worker();
  direct.disc_generation_ = FakeDisc::instance().info.generation;
  direct.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(direct.disc_id_, FakeDisc::instance().info.game_id, sizeof(direct.disc_id_));
  CHECK(direct.session_.require_authentication());
  ++FakeDisc::instance().info.generation;
  CHECK(direct.update() == MOD_OK);
  CHECK(direct.session_.snapshot().state == dusk::ra::core::SessionState::WaitingForDisc);
  CHECK(direct.disc_generation_ == 0);
  CHECK(direct.session_.begin_hashing_disc());
  CHECK(direct.session_.require_authentication());
  direct.disc_generation_ = FakeDisc::instance().info.generation;
  direct.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(direct.disc_id_, FakeDisc::instance().info.game_id, sizeof(direct.disc_id_));
  CHECK(direct.session_.invalidate());
  FakeHttp::instance().pending.clear();
  FakeDisc::instance().info_result = DISC_UNAVAILABLE;
  CHECK(direct.update() == MOD_OK);
  CHECK(direct.session_.snapshot().state == dusk::ra::core::SessionState::WaitingForDisc);
  CHECK(FakeHttp::instance().pending.empty());
  CHECK(direct.shutdown() == MOD_OK);
}

void test_completion_ownership() {
  std::cerr << "running completion ownership validation\n";
  prepare_direct_runtime();
  RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(direct.initialize() == MOD_OK);
  const auto hash = synthetic_hash();
  const char* hashes[] = {hash.data()};
  RaProviderDesc matching = descriptor(hashes, 1);
  std::uint64_t handle = 0;
  CHECK(direct.register_provider(provider_context, &matching, &handle) == MOD_OK);
  CHECK(direct.update() == MOD_OK);
  CHECK(wait_for_worker_completion(direct));
  RaProviderState state = direct_state(direct, handle);
  CHECK(state.session_state == RA_SESSION_HASHING_DISC);
  CHECK(state.game_hash[0] == '\0');
  CHECK(direct.update() == MOD_OK);
  state = direct_state(direct, handle);
  CHECK(state.session_state == RA_SESSION_BLOCKED);
  CHECK(direct.shutdown() == MOD_OK);
}

void test_stale_provider_epoch() {
  std::cerr << "running stale provider epoch validation\n";
  prepare_direct_runtime();
  RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(direct.initialize() == MOD_OK);
  const auto hash = synthetic_hash();
  const char* hashes[] = {hash.data()};
  RaProviderDesc matching = descriptor(hashes, 1);
  std::uint64_t old_handle = 0;
  CHECK(direct.register_provider(provider_context, &matching, &old_handle) == MOD_OK);
  FakeDisc::instance().block_reads = true;
  CHECK(direct.update() == MOD_OK);
  CHECK(wait_for_blocked_read());
  const RaProviderState old_state = direct_state(direct, old_handle);
  CHECK(old_state.session_state == RA_SESSION_HASHING_DISC);

  CHECK(direct.unregister_provider(provider_context, old_handle) == MOD_OK);
  std::uint64_t new_handle = 0;
  CHECK(direct.register_provider(provider_context, &matching, &new_handle) == MOD_OK);
  const RaProviderState new_state = direct_state(direct, new_handle);
  CHECK(new_handle != old_handle);
  CHECK(new_state.session_generation != old_state.session_generation);
  CHECK(new_state.provider_generation != old_state.provider_generation);
  CHECK(new_state.session_state == RA_SESSION_WAITING_FOR_DISC);
  CHECK(new_state.game_hash[0] == '\0');

  release_blocked_read();
  CHECK(wait_for_worker_completion(direct));
  {
    std::lock_guard<std::mutex> lock(direct.completion_mutex_);
    CHECK(direct.completion_.has_value());
    if (direct.completion_) {
      CHECK(direct.completion_->job.provider_handle == old_handle);
      CHECK(direct.completion_->job.provider_generation == old_state.provider_generation);
      CHECK(direct.completion_->job.session_generation == old_state.session_generation);
    }
  }
  CHECK(direct.update() == MOD_OK);
  RaProviderState state = direct_state(direct, new_handle);
  CHECK(state.session_state == RA_SESSION_HASHING_DISC);
  CHECK(state.session_generation == new_state.session_generation);
  CHECK(state.provider_generation == new_state.provider_generation);
  CHECK(state.game_hash[0] == '\0');
  CHECK(wait_for_worker_completion(direct));
  CHECK(direct.update() == MOD_OK);
  state = direct_state(direct, new_handle);
  CHECK(state.session_state == RA_SESSION_BLOCKED);
  CHECK(direct.shutdown() == MOD_OK);
}

void test_fail_closed_disc_inputs() {
  std::cerr << "running fail-closed disc input validation\n";
  {
    prepare_direct_runtime();
    RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
    CHECK(direct.initialize() == MOD_OK);
    const auto hash = synthetic_hash();
    const char* hashes[] = {hash.data()};
    RaProviderDesc matching = descriptor(hashes, 1);
    std::uint64_t handle = 0;
    CHECK(direct.register_provider(provider_context, &matching, &handle) == MOD_OK);
    FakeDisc::instance().read_result = DISC_OUT_OF_RANGE;
    CHECK(direct.update() == MOD_OK);
    CHECK(wait_for_worker_completion(direct));
    CHECK(direct.update() == MOD_OK);
    const RaProviderState state = direct_state(direct, handle);
    CHECK(state.session_state == RA_SESSION_BLOCKED);
    CHECK(state.game_hash[0] == '\0');
    CHECK(FakeDisc::instance().read_count.load() != 0);
    CHECK(direct.shutdown() == MOD_OK);
  }
  {
    prepare_direct_runtime();
    RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
    CHECK(direct.initialize() == MOD_OK);
    const auto hash = synthetic_hash();
    const char* hashes[] = {hash.data()};
    RaProviderDesc matching = descriptor(hashes, 1);
    std::uint64_t handle = 0;
    CHECK(direct.register_provider(provider_context, &matching, &handle) == MOD_OK);
    FakeDisc::instance().info_result = DISC_IO_ERROR;
    CHECK(direct.update() == MOD_OK);
    const RaProviderState state = direct_state(direct, handle);
    CHECK(state.session_state == RA_SESSION_BLOCKED);
    CHECK(state.game_hash[0] == '\0');
    CHECK(FakeDisc::instance().read_count.load() == 0);
    CHECK(direct.shutdown() == MOD_OK);
  }
  {
    prepare_direct_runtime();
    RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
    CHECK(direct.initialize() == MOD_OK);
    const auto hash = synthetic_hash();
    const char* hashes[] = {hash.data()};
    RaProviderDesc matching = descriptor(hashes, 1);
    std::uint64_t handle = 0;
    CHECK(direct.register_provider(provider_context, &matching, &handle) == MOD_OK);
    FakeDisc::instance().info.generation = 0;
    CHECK(direct.update() == MOD_OK);
    const RaProviderState state = direct_state(direct, handle);
    CHECK(state.session_state == RA_SESSION_BLOCKED);
    CHECK(state.game_hash[0] == '\0');
    CHECK(FakeDisc::instance().read_count.load() == 0);
    CHECK(direct.shutdown() == MOD_OK);
  }
  {
    prepare_direct_runtime();
    RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
    CHECK(direct.initialize() == MOD_OK);
    const auto hash = synthetic_hash();
    const char* hashes[] = {hash.data()};
    RaProviderDesc matching = descriptor(hashes, 1);
    std::uint64_t handle = 0;
    CHECK(direct.register_provider(provider_context, &matching, &handle) == MOD_OK);
    FakeDisc::instance().info.logical_size = 0;
    CHECK(direct.update() == MOD_OK);
    const RaProviderState state = direct_state(direct, handle);
    CHECK(state.session_state == RA_SESSION_BLOCKED);
    CHECK(state.game_hash[0] == '\0');
    CHECK(FakeDisc::instance().read_count.load() == 0);
    CHECK(direct.shutdown() == MOD_OK);
  }
  {
    prepare_direct_runtime();
    RuntimeCore direct(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
    CHECK(direct.initialize() == MOD_OK);
    const auto hash = synthetic_hash();
    const char* hashes[] = {hash.data()};
    RaProviderDesc matching = descriptor(hashes, 1);
    std::uint64_t handle = 0;
    CHECK(direct.register_provider(provider_context, &matching, &handle) == MOD_OK);
    FakeDisc::instance().info.game_id[0] = '_';
    CHECK(direct.update() == MOD_OK);
    const RaProviderState state = direct_state(direct, handle);
    CHECK(state.session_state == RA_SESSION_BLOCKED);
    CHECK(state.game_hash[0] == '\0');
    CHECK(FakeDisc::instance().read_count.load() == 0);
    CHECK(direct.shutdown() == MOD_OK);
  }
}

void test_shutdown_join() {
  std::cerr << "running cancellation and shutdown join validation\n";
  const RaAwardService* service = nullptr;
  initialize(service);
  const auto hash = synthetic_hash();
  const char* hashes[] = {hash.data()};
  std::uint64_t handle = 0;
  RaProviderDesc matching = descriptor(hashes, 1);
  CHECK(service->register_provider(provider_context, &matching, &handle) == MOD_OK);
  FakeDisc::instance().block_reads = true;
  CHECK(mod_update(nullptr) == MOD_OK);
  CHECK(wait_for_blocked_read());
  std::thread releaser([] {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    release_blocked_read();
  });
  shutdown();
  releaser.join();
  CHECK(mod_update(nullptr) == MOD_UNAVAILABLE);
}

void test_exhaustion_fail_closed() {
  std::cerr << "running handle and generation exhaustion validation\n";

  prepare_direct_runtime();
  RuntimeCore handle_runtime(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(handle_runtime.initialize() == MOD_OK);
  const auto handle_hash = synthetic_hash();
  const char* handle_hashes[] = {handle_hash.data()};
  RaProviderDesc handle_desc = descriptor(handle_hashes, 1);
  handle_runtime.next_handle_ = std::numeric_limits<std::uint64_t>::max();
  std::uint64_t exhausted_handle = 0;
  CHECK(handle_runtime.register_provider(provider_context, &handle_desc, &exhausted_handle) == MOD_ERROR);
  CHECK(handle_runtime.register_provider(provider_context, &handle_desc, &exhausted_handle) == MOD_ERROR);
  CHECK(exhausted_handle == 0);
  CHECK(!handle_runtime.provider_.has_value());
  CHECK(handle_runtime.next_handle_ == std::numeric_limits<std::uint64_t>::max());
  CHECK(handle_runtime.public_state(handle_runtime.session_.snapshot().state) == RA_SESSION_BLOCKED);
  CHECK(handle_runtime.shutdown() == MOD_OK);

  prepare_direct_runtime();
  RuntimeCore provider_runtime(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(provider_runtime.initialize() == MOD_OK);
  const auto provider_hash = synthetic_hash();
  const char* provider_hashes[] = {provider_hash.data()};
  RaProviderDesc provider_desc = descriptor(provider_hashes, 1);
  provider_runtime.provider_generation_ = std::numeric_limits<std::uint64_t>::max();
  CHECK(provider_runtime.register_provider(provider_context, &provider_desc, &exhausted_handle) == MOD_ERROR);
  CHECK(provider_runtime.register_provider(provider_context, &provider_desc, &exhausted_handle) == MOD_ERROR);
  CHECK(!provider_runtime.provider_.has_value());
  CHECK(provider_runtime.provider_generation_ == std::numeric_limits<std::uint64_t>::max());
  CHECK(provider_runtime.public_state(provider_runtime.session_.snapshot().state) == RA_SESSION_BLOCKED);
  CHECK(provider_runtime.shutdown() == MOD_OK);

  prepare_direct_runtime();
  RuntimeCore unregister_runtime(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(unregister_runtime.initialize() == MOD_OK);
  const auto unregister_hash = synthetic_hash();
  const char* unregister_hashes[] = {unregister_hash.data()};
  RaProviderDesc unregister_desc = descriptor(unregister_hashes, 1);
  std::uint64_t unregister_handle = 0;
  CHECK(unregister_runtime.register_provider(provider_context, &unregister_desc, &unregister_handle) == MOD_OK);
  unregister_runtime.provider_generation_ = std::numeric_limits<std::uint64_t>::max();
  CHECK(unregister_runtime.unregister_provider(provider_context, unregister_handle) == MOD_ERROR);
  CHECK(unregister_runtime.unregister_provider(provider_context, unregister_handle) == MOD_INVALID_ARGUMENT);
  CHECK(!unregister_runtime.provider_.has_value());
  CHECK(unregister_runtime.provider_generation_ == std::numeric_limits<std::uint64_t>::max());
  CHECK(unregister_runtime.public_state(unregister_runtime.session_.snapshot().state) ==
      RA_SESSION_BLOCKED);
  CHECK(unregister_runtime.shutdown() == MOD_OK);

  prepare_direct_runtime();
  RuntimeCore session_runtime(&host_service, &disc_service, &http_service, &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(session_runtime.initialize() == MOD_OK);
  const auto session_hash = synthetic_hash();
  const char* session_hashes[] = {session_hash.data()};
  RaProviderDesc session_desc = descriptor(session_hashes, 1);
  session_runtime.session_.generation_ = std::numeric_limits<std::uint64_t>::max();
  CHECK(session_runtime.register_provider(provider_context, &session_desc, &exhausted_handle) == MOD_ERROR);
  CHECK(session_runtime.register_provider(provider_context, &session_desc, &exhausted_handle) == MOD_ERROR);
  CHECK(!session_runtime.provider_.has_value());
  CHECK(session_runtime.session_.generation_ == std::numeric_limits<std::uint64_t>::max());
  CHECK(session_runtime.public_state(session_runtime.session_.snapshot().state) == RA_SESSION_BLOCKED);
  CHECK(session_runtime.shutdown() == MOD_ERROR);
}

void test_submit_fact_runtime() {
  std::cerr << "running focused durable fact acceptance\n";
  prepare_direct_runtime();
  account_secret_storage_fake_init(&secret_fake, core_context);
  CHECK(catalog_persistent_storage_fake_init(&persistent_fake, core_context));
  RuntimeCore runtime(&host_service, &disc_service, &http_service,
                      &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(runtime.initialize() == MOD_OK);

  const MappingSpec* real_mapping = nullptr;
  for (const auto& mapping : kMappingSpecs)
    if (mapping.achievement_id == 398928u)
      real_mapping = &mapping;
  CHECK(real_mapping != nullptr);

  const char* hashes[] = {"0d02d0c796d09d6df9109ffba0dca877"};
  RaMappingDefinition mappings[] = {
      {sizeof(RaMappingDefinition), 398928u, {0}},
      {sizeof(RaMappingDefinition), 502u, {0}},
      {sizeof(RaMappingDefinition), 503u, {0}},
  };
  const char* revisions[] = {
      real_mapping->revision, "m5b-second", "m5b-third"};
  const std::uint32_t flags[] = {
      RA_MAPPING_LIVE_READY, RA_MAPPING_LIVE_READY, RA_MAPPING_LIVE_READY};
  RaProviderDesc desc = RA_PROVIDER_DESC_INIT;
  desc.game_id = 3934;
  desc.console_id = RC_CONSOLE_GAMECUBE;
  desc.allowed_hashes = hashes;
  desc.allowed_hash_count = 1;
  desc.mappings = mappings;
  desc.mapping_count = 3;
  desc.mapping_revisions = revisions;
  desc.mapping_flags = flags;
  std::uint64_t handle = 0;
  struct OldProviderDesc {
    uint32_t struct_size;
    uint32_t game_id;
    uint32_t console_id;
    const char* const* allowed_hashes;
    size_t allowed_hash_count;
    const RaMappingDefinition* mappings;
    size_t mapping_count;
  };
  RaMappingDefinition old_mappings[] = {
      {sizeof(RaMappingDefinition), 41u, {1}},
      {sizeof(RaMappingDefinition), 42u, {2}},
  };
  OldProviderDesc old = {RA_PROVIDER_DESC_V1_SIZE, 3934u, RC_CONSOLE_GAMECUBE, hashes, 1,
                         old_mappings, 2};
  CHECK(runtime.register_provider(provider_context,
                                  reinterpret_cast<const RaProviderDesc*>(&old), &handle) == MOD_OK);
  CHECK(runtime.provider_->submission_mappings.size() == 2);
  CHECK(runtime.provider_->submission_mappings[0].achievement_id == 41u);
  CHECK(runtime.provider_->submission_mappings[1].achievement_id == 42u);
  CHECK(runtime.unregister_provider(provider_context, handle) == MOD_OK);
  CHECK(runtime.register_provider(provider_context, &desc, &handle) == MOD_OK);
  CHECK(runtime.provider_->submission_mappings.size() == 3);
  CHECK(runtime.provider_->submission_mappings[0].achievement_id == 398928u);
  CHECK(runtime.provider_->submission_mappings[1].achievement_id == 502u);
  CHECK(runtime.orchestrator_ != nullptr);
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->mapping_statuses_ = {
        MappingDefinitionStatus::Matched,
        MappingDefinitionStatus::Matched,
        MappingDefinitionStatus::Matched,
    };
  }

  std::memcpy(runtime.game_hash_, hashes[0], 33);
  runtime.disc_generation_ = FakeDisc::instance().info.generation;
  runtime.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(runtime.disc_id_, FakeDisc::instance().info.game_id, sizeof(runtime.disc_id_));
  const char* path =
      "intents/3f071341fe16d0aa6a6c4c646fe38f96b6deef2a776957060feb5bd06ab88bd0/"
      "3934-0d02d0c796d09d6df9109ffba0dca877.v1";
  CHECK(catalog_persistent_storage_fake_set_expected_path(&persistent_fake, path));

  std::array<std::uint8_t, 4> evidence{{'f', 'a', 'c', 't'}};
  RaFactSubmission fact = RA_FACT_SUBMISSION_INIT;
  fact.achievement_id = 398928u;
  fact.fact_fingerprint[0] = 0x42;
  fact.occurred_at_unix_ms = 1700000000000ull;
  fact.monotonic_sequence = 7;
  fact.evidence = evidence.data();
  fact.evidence_size = evidence.size();
  RaFactSubmission gated_fact = fact;
  gated_fact.evidence = reinterpret_cast<const std::uint8_t*>(UINTPTR_MAX);
  gated_fact.evidence_size = 1;
  const unsigned reads_before_status_gate = persistent_fake.read_calls;
  const unsigned writes_before_status_gate = persistent_fake.write_calls;
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->mapping_statuses_[0] = MappingDefinitionStatus::Missing;
  }
  CHECK(runtime.submit_fact(provider_context, handle, &gated_fact) == MOD_UNAVAILABLE);
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->mapping_statuses_[0] = MappingDefinitionStatus::Changed;
  }
  CHECK(runtime.submit_fact(provider_context, handle, &gated_fact) == MOD_UNAVAILABLE);
  CHECK(persistent_fake.read_calls == reads_before_status_gate);
  CHECK(persistent_fake.write_calls == writes_before_status_gate);
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->mapping_statuses_[0] = MappingDefinitionStatus::Matched;
  }
  CHECK(activate_via_runtime_update(runtime, {}));
  const unsigned writes_before = persistent_fake.write_calls;
  CHECK(runtime.submit_fact(provider_context, handle, &fact) == MOD_OK);
  CHECK(persistent_fake.write_calls == writes_before + 1);
  CHECK(persistent_fake.path_matched);
  CHECK(persistent_fake.remove_calls == 0);
  IntentStoreView view;
  CHECK(runtime.intent_store_->view(&view) == IntentStoreResult::Ok);
  CHECK(view.intents->size() == 1);
  const DurableIntent& stored = view.intents->front();
  CHECK(stored.achievement_id == 398928u);
  CHECK(stored.mapping_revision == real_mapping->revision);
  CHECK(stored.fact_time_unix_ms == fact.occurred_at_unix_ms);
  CHECK(stored.sequence == fact.monotonic_sequence);
  CHECK(stored.fact_fingerprint[0] == 0x42);
  CHECK(stored.evidence == std::vector<std::uint8_t>(evidence.begin(), evidence.end()));

  const unsigned stable_writes = persistent_fake.write_calls;
  CHECK(runtime.submit_fact(provider_context, handle, &fact) == MOD_CONFLICT);
  RaFactSubmission duplicate_fingerprint = fact;
  duplicate_fingerprint.achievement_id = 502;
  CHECK(runtime.submit_fact(provider_context, handle, &duplicate_fingerprint) == MOD_CONFLICT);
  CHECK(persistent_fake.write_calls == stable_writes);

  RaFactSubmission future = fact;
  future.struct_size = sizeof(RaFactSubmission) + 8;
  future.achievement_id = 502;
  future.fact_fingerprint[0] = 0x43;
  CHECK(runtime.submit_fact(provider_context, handle, &future) == MOD_OK);

  persistent_fake.read_result = PERSISTENT_STORAGE_CORRUPT;
  runtime.intent_store_.reset();
  runtime.intent_identity_.reset();
  CHECK(runtime.submit_fact(provider_context, handle, &future) == MOD_UNAVAILABLE);
  persistent_fake.read_result = PERSISTENT_STORAGE_IO_ERROR;
  runtime.intent_store_.reset();
  runtime.intent_identity_.reset();
  CHECK(runtime.submit_fact(provider_context, handle, &future) == MOD_UNAVAILABLE);
  persistent_fake.read_result = PERSISTENT_STORAGE_OK;
  runtime.intent_store_.reset();
  runtime.intent_identity_.reset();
  persistent_fake.write_result = PERSISTENT_STORAGE_IO_ERROR;
  RaFactSubmission write_failure = future;
  write_failure.achievement_id = 503;
  write_failure.fact_fingerprint[0] = 0x44;
  CHECK(runtime.submit_fact(provider_context, handle, &write_failure) == MOD_UNAVAILABLE);
  persistent_fake.write_result = PERSISTENT_STORAGE_QUOTA_EXCEEDED;
  runtime.intent_store_.reset();
  runtime.intent_identity_.reset();
  write_failure.fact_fingerprint[0] = 0x45;
  CHECK(runtime.submit_fact(provider_context, handle, &write_failure) == MOD_UNAVAILABLE);
  persistent_fake.write_result = PERSISTENT_STORAGE_OK;
  CHECK(activate_via_runtime_update(runtime, {}));
  const unsigned before_gate_checks = persistent_fake.write_calls;

  const std::uint8_t* bad = reinterpret_cast<const std::uint8_t*>(UINTPTR_MAX);
  RaFactSubmission invalid = fact;
  invalid.evidence = bad;
  invalid.evidence_size = 1;
  CHECK(runtime.submit_fact(other_context, handle, &invalid) == MOD_INVALID_ARGUMENT);
  std::thread wrong_thread([&] {
    CHECK(runtime.submit_fact(provider_context, handle, &invalid) == MOD_UNAVAILABLE);
  });
  wrong_thread.join();
  for (const SessionState state : {SessionState::Disabled, SessionState::WaitingForDisc,
                                   SessionState::HashingDisc, SessionState::UnsupportedDisc,
                                   SessionState::NeedsAuthentication, SessionState::Authenticating,
                                   SessionState::FetchingCatalog, SessionState::StartingSession,
                                   SessionState::OfflineActive, SessionState::Blocked,
                                   SessionState::ShuttingDown}) {
    {
      std::lock_guard<std::mutex> lock(runtime.session_.mutex_);
      runtime.session_.state_ = state;
    }
    CHECK(runtime.submit_fact(provider_context, handle, &invalid) == MOD_UNAVAILABLE);
  }
  {
    std::lock_guard<std::mutex> lock(runtime.session_.mutex_);
    runtime.session_.state_ = SessionState::Active;
    runtime.session_.remote_unlocks_ = {398928u};
  }
  CHECK(runtime.submit_fact(provider_context, handle, &invalid) == MOD_CONFLICT);
  CHECK(persistent_fake.write_calls == before_gate_checks);

  runtime.session_.remote_unlocks_.clear();
  RaFactSubmission truncated = fact;
  truncated.struct_size = sizeof(RaFactSubmission) - 1;
  CHECK(runtime.submit_fact(provider_context, handle, &truncated) == MOD_INVALID_ARGUMENT);
  RaFactSubmission zero = fact;
  zero.achievement_id = 0;
  CHECK(runtime.submit_fact(provider_context, handle, &zero) == MOD_INVALID_ARGUMENT);
  zero = fact;
  std::fill(std::begin(zero.fact_fingerprint), std::end(zero.fact_fingerprint), 0);
  CHECK(runtime.submit_fact(provider_context, handle, &zero) == MOD_INVALID_ARGUMENT);
  zero = fact;
  zero.occurred_at_unix_ms = 0;
  CHECK(runtime.submit_fact(provider_context, handle, &zero) == MOD_INVALID_ARGUMENT);
  zero = fact;
  zero.monotonic_sequence = 0;
  CHECK(runtime.submit_fact(provider_context, handle, &zero) == MOD_INVALID_ARGUMENT);
  zero = fact;
  zero.evidence = nullptr;
  CHECK(runtime.submit_fact(provider_context, handle, &zero) == MOD_INVALID_ARGUMENT);
  zero = fact;
  zero.evidence_size = IntentStore::kMaxEvidence + 1;
  CHECK(runtime.submit_fact(provider_context, handle, &zero) == MOD_INVALID_ARGUMENT);
  zero = fact;
  zero.evidence = evidence.data();
  zero.evidence_size = 2;
  evidence[0] = 0xc0;
  evidence[1] = 0x80;
  CHECK(runtime.submit_fact(provider_context, handle, &zero) == MOD_INVALID_ARGUMENT);
  evidence = {{'f', 'a', 'c', 't'}};
  CHECK(runtime.unregister_provider(provider_context, handle) == MOD_OK);
  CHECK(persistent_fake.remove_calls == 0);
  CHECK(runtime.shutdown() == MOD_OK);
  CHECK(persistent_fake.remove_calls == 0);
  RuntimeCore reopened(&host_service, &disc_service, &http_service,
                       &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(reopened.initialize() == MOD_OK);
  std::uint64_t reopened_handle = 0;
  CHECK(reopened.register_provider(provider_context, &desc, &reopened_handle) == MOD_OK);
  CHECK(reopened.account_->load() == AccountStateResult::Ok);
  {
    std::lock_guard<std::mutex> lock(reopened.orchestrator_->mutex_);
    reopened.orchestrator_->catalog_source_ = dusk::ra::core::CatalogSource::Fresh;
    reopened.orchestrator_->mapping_statuses_ = {
        MappingDefinitionStatus::Matched,
        MappingDefinitionStatus::Matched,
        MappingDefinitionStatus::Matched,
    };
  }
  {
    std::lock_guard<std::mutex> lock(reopened.session_.mutex_);
    reopened.session_.state_ = SessionState::Active;
    reopened.session_.remote_unlocks_.clear();
  }
  std::memcpy(reopened.game_hash_, hashes[0], 33);
  reopened.disc_generation_ = FakeDisc::instance().info.generation;
  reopened.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(reopened.disc_id_, FakeDisc::instance().info.game_id, sizeof(reopened.disc_id_));
  CHECK(reopened.update() == MOD_OK);
  CHECK(reopened.submit_fact(provider_context, reopened_handle, &fact) == MOD_CONFLICT);
  CHECK(reopened.unregister_provider(provider_context, reopened_handle) == MOD_OK);
  CHECK(reopened.shutdown() == MOD_OK);
  CHECK(persistent_fake.remove_calls == 0);
  account_secret_storage_fake_destroy(&secret_fake);
  catalog_persistent_storage_fake_destroy(&persistent_fake);
}

void test_runtime_award_scheduler() {
  std::cerr << "running runtime award scheduler integration\n";
  prepare_direct_runtime();
  account_secret_storage_fake_init(&secret_fake, core_context);
  CHECK(catalog_persistent_storage_fake_init(&persistent_fake, core_context));
  FakeHttp::instance().reset();

  const char* hashes[] = {"0d02d0c796d09d6df9109ffba0dca877"};
  RaMappingDefinition mappings[] = {
      {sizeof(RaMappingDefinition), 701u, {0}},
      {sizeof(RaMappingDefinition), 702u, {0}},
  };
  const char* revisions[] = {"m5h-first", "m5h-second"};
  const std::uint32_t flags[] = {RA_MAPPING_LIVE_READY, RA_MAPPING_LIVE_READY};
  RaProviderDesc desc = RA_PROVIDER_DESC_INIT;
  desc.game_id = 3934;
  desc.console_id = RC_CONSOLE_GAMECUBE;
  desc.allowed_hashes = hashes;
  desc.allowed_hash_count = 1;
  desc.mappings = mappings;
  desc.mapping_count = 2;
  desc.mapping_revisions = revisions;
  desc.mapping_flags = flags;

  RuntimeCore runtime(&host_service, &disc_service, &http_service,
                      &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(runtime.initialize() == MOD_OK);
  std::uint64_t handle = 0;
  CHECK(runtime.register_provider(provider_context, &desc, &handle) == MOD_OK);
  CHECK(catalog_persistent_storage_fake_set_expected_path(
      &persistent_fake,
      "intents/3f071341fe16d0aa6a6c4c646fe38f96b6deef2a776957060feb5bd06ab88bd0/"
      "3934-0d02d0c796d09d6df9109ffba0dca877.v1"));
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->mapping_statuses_ = {
        MappingDefinitionStatus::Matched, MappingDefinitionStatus::Matched};
  }
  std::memcpy(runtime.game_hash_, hashes[0], 33);
  runtime.disc_generation_ = FakeDisc::instance().info.generation;
  runtime.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(runtime.disc_id_, FakeDisc::instance().info.game_id, sizeof(runtime.disc_id_));
  CHECK(activate_via_runtime_update(runtime, {}));
  CHECK(runtime.award_scheduler_ != nullptr);
  CHECK(FakeHttp::instance().pending.empty());

  std::array<std::uint8_t, 1> evidence{{0x41}};
  auto fact = [&](std::uint32_t id, std::uint8_t fingerprint) {
    RaFactSubmission value = RA_FACT_SUBMISSION_INIT;
    value.achievement_id = id;
    value.fact_fingerprint[0] = fingerprint;
    value.occurred_at_unix_ms = 1700000000000ull;
    value.monotonic_sequence = id;
    value.evidence = evidence.data();
    value.evidence_size = evidence.size();
    return value;
  };
  RaFactSubmission first = fact(701, 0x71);
  CHECK(runtime.submit_fact(provider_context, handle, &first) == MOD_OK);
  {
    std::lock_guard<std::mutex> lock(runtime.session_.mutex_);
    runtime.session_.state_ = SessionState::OfflineActive;
  }
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.empty());
  {
    std::lock_guard<std::mutex> lock(runtime.session_.mutex_);
    runtime.session_.state_ = SessionState::Active;
  }
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.size() == 1);
  CHECK(FakeHttp::instance().pending[0].url.rfind("https://", 0) == 0);
  CHECK(FakeHttp::instance().pending[0].body.find("a=701") != std::string::npos);
  CHECK(FakeHttp::instance().pending[0].body.find("h=0") != std::string::npos);
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.size() == 1);

  FakeHttp::instance().deliver(0, HTTP_RESULT_TIMEOUT, 0, {});
  CHECK(runtime.update() == MOD_OK);
  CHECK(runtime.award_scheduler_ != nullptr);
  CHECK(FakeHttp::instance().pending.size() == 1);

  RaFactSubmission second = fact(702, 0x72);
  CHECK(runtime.submit_fact(provider_context, handle, &second) == MOD_OK);
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.size() == 2);
  CHECK(FakeHttp::instance().pending[1].body.find("a=702") != std::string::npos);
  CHECK(runtime.unregister_provider(provider_context, handle) == MOD_OK);
  CHECK(FakeHttp::instance().pending[1].canceled);
  CHECK(runtime.award_scheduler_ == nullptr);
  CHECK(runtime.intent_store_ == nullptr);
  FakeHttp::instance().deliver(1, HTTP_RESULT_TIMEOUT, 0, {});

  CHECK(runtime.register_provider(provider_context, &desc, &handle) == MOD_OK);
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->mapping_statuses_ = {
        MappingDefinitionStatus::Matched, MappingDefinitionStatus::Matched};
  }
  std::memcpy(runtime.game_hash_, hashes[0], 33);
  runtime.disc_generation_ = FakeDisc::instance().info.generation;
  runtime.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(runtime.disc_id_, FakeDisc::instance().info.game_id, sizeof(runtime.disc_id_));
  CHECK(activate_via_runtime_update(runtime, {}));
  CHECK(FakeHttp::instance().pending.size() == 3);
  CHECK(FakeHttp::instance().pending[2].body.find("a=701") != std::string::npos);
  FakeHttp::instance().deliver(
      2, HTTP_RESULT_OK, 200,
      R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":701,"AchievementsRemaining":1})");
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.size() == 4);
  CHECK(FakeHttp::instance().pending[3].body.find("a=702") != std::string::npos);
  FakeHttp::instance().deliver(
      3, HTTP_RESULT_OK, 200,
      R"({"Success":false,"Error":"Authentication failed"})");
  CHECK(runtime.update() == MOD_OK);
  CHECK(runtime.session_.snapshot().state == SessionState::Active);
  CHECK(runtime.award_scheduler_ == nullptr);
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.size() == 4);

  IntentStoreView view{};
  CHECK(runtime.intent_store_->view(&view) == IntentStoreResult::Ok);
  CHECK(view.intents->size() == 2);
  CHECK((*view.intents)[0].achievement_id == 701 &&
        (*view.intents)[0].state == DurableIntentState::Confirmed);
  CHECK((*view.intents)[1].achievement_id == 702 &&
        (*view.intents)[1].state == DurableIntentState::Queued);

  CHECK(runtime.unregister_provider(provider_context, handle) == MOD_OK);
  CHECK(runtime.shutdown() == MOD_OK);
  account_secret_storage_fake_destroy(&secret_fake);
  catalog_persistent_storage_fake_destroy(&persistent_fake);
}

void test_all_tp_mappings_live_ready() {
  std::cerr << "running TP mapping live-ready flags\n";
  for (const auto& mapping : kMappingSpecs)
    CHECK(mapping.live_ready);
}

void test_runtime_update_lifecycle_reconciliation() {
  std::cerr << "running end-to-end runtime update reconciliation\n";
  prepare_direct_runtime();
  account_secret_storage_fake_init(&secret_fake, core_context);
  CHECK(catalog_persistent_storage_fake_init(&persistent_fake, core_context));

  const char* hashes[] = {"0d02d0c796d09d6df9109ffba0dca877"};
  RaMappingDefinition mappings[] = {
      {sizeof(RaMappingDefinition), 601u, {0}},
      {sizeof(RaMappingDefinition), 602u, {0}},
      {sizeof(RaMappingDefinition), 603u, {0}},
      {sizeof(RaMappingDefinition), 604u, {0}},
  };
  const char* revisions[] = {"m5d-remote", "m5d-non-live", "m5d-mismatch", "m5d-queued"};
  const std::uint32_t all_live_flags[] = {
      RA_MAPPING_LIVE_READY, RA_MAPPING_LIVE_READY, RA_MAPPING_LIVE_READY,
      RA_MAPPING_LIVE_READY};
  RaProviderDesc desc = RA_PROVIDER_DESC_INIT;
  desc.game_id = 3934;
  desc.console_id = RC_CONSOLE_GAMECUBE;
  desc.allowed_hashes = hashes;
  desc.allowed_hash_count = 1;
  desc.mappings = mappings;
  desc.mapping_count = 4;
  desc.mapping_revisions = revisions;
  desc.mapping_flags = all_live_flags;

  RuntimeCore runtime(&host_service, &disc_service, &http_service,
                      &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(runtime.initialize() == MOD_OK);
  std::uint64_t handle = 0;
  CHECK(runtime.register_provider(provider_context, &desc, &handle) == MOD_OK);
  CHECK(catalog_persistent_storage_fake_set_expected_path(
      &persistent_fake,
      "intents/3f071341fe16d0aa6a6c4c646fe38f96b6deef2a776957060feb5bd06ab88bd0/"
      "3934-0d02d0c796d09d6df9109ffba0dca877.v1"));
  std::memcpy(runtime.game_hash_, hashes[0], 33);
  runtime.disc_generation_ = FakeDisc::instance().info.generation;
  runtime.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(runtime.disc_id_, FakeDisc::instance().info.game_id, sizeof(runtime.disc_id_));
  {
    std::lock_guard<std::mutex> lock(runtime.orchestrator_->mutex_);
    runtime.orchestrator_->mapping_statuses_ = {
        MappingDefinitionStatus::Matched, MappingDefinitionStatus::Matched,
        MappingDefinitionStatus::Matched, MappingDefinitionStatus::Matched};
  }
  CHECK(activate_via_runtime_update(runtime, {}));
  CHECK(runtime.session_.snapshot().state == SessionState::Active);
  CHECK(runtime.intents_ready_generation_.has_value());
  const auto ready_generation = runtime.intents_ready_generation_;
  const unsigned stable_reads = persistent_fake.read_calls;
  const unsigned stable_writes = persistent_fake.write_calls;
  CHECK(runtime.update() == MOD_OK);
  CHECK(runtime.update() == MOD_OK);
  CHECK(persistent_fake.read_calls == stable_reads);
  CHECK(persistent_fake.write_calls == stable_writes);

  std::array<std::uint8_t, 1> evidence{{0x41}};
  for (std::uint32_t achievement : {601u, 602u, 603u, 604u}) {
    RaFactSubmission fact = RA_FACT_SUBMISSION_INIT;
    fact.achievement_id = achievement;
    fact.fact_fingerprint[0] = static_cast<std::uint8_t>(achievement);
    fact.occurred_at_unix_ms = achievement;
    fact.monotonic_sequence = achievement;
    fact.evidence = evidence.data();
    fact.evidence_size = evidence.size();
    CHECK(runtime.submit_fact(provider_context, handle, &fact) == MOD_OK);
  }
  CHECK(runtime.intents_ready_generation_ == ready_generation);
  runtime.on_lifecycle(core_context, provider_context, MOD_LIFECYCLE_DETACHED);
  CHECK(!runtime.provider_);
  CHECK(!runtime.intent_store_);
  CHECK(!runtime.intent_identity_);
  CHECK(!runtime.intents_ready_generation_);

  CHECK(runtime.shutdown() == MOD_OK);
  RuntimeCore reopened(&host_service, &disc_service, &http_service,
                       &persistent_fake.service, &secret_fake.service, core_context);
  CHECK(reopened.initialize() == MOD_OK);
  std::uint64_t reopened_handle = 0;
  const std::uint32_t current_flags[] = {
      RA_MAPPING_LIVE_READY, 0, RA_MAPPING_LIVE_READY, RA_MAPPING_LIVE_READY};
  RaProviderDesc current_desc = desc;
  current_desc.mapping_flags = current_flags;
  CHECK(reopened.register_provider(provider_context, &current_desc, &reopened_handle) == MOD_OK);
  {
    std::lock_guard<std::mutex> lock(reopened.orchestrator_->mutex_);
    reopened.orchestrator_->mapping_statuses_ = {
        MappingDefinitionStatus::Matched, MappingDefinitionStatus::Missing,
        MappingDefinitionStatus::Changed, MappingDefinitionStatus::Matched};
  }
  std::memcpy(reopened.game_hash_, hashes[0], 33);
  reopened.disc_generation_ = FakeDisc::instance().info.generation;
  reopened.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(reopened.disc_id_, FakeDisc::instance().info.game_id, sizeof(reopened.disc_id_));
  CHECK(activate_via_runtime_update(reopened, {601}));
  CHECK(reopened.intents_ready_generation_.has_value());
  IntentStoreView view;
  CHECK(reopened.intent_store_->view(&view) == IntentStoreResult::Ok);
  CHECK(view.intents->size() == 4);
  CHECK((*view.intents)[0].state == DurableIntentState::Confirmed);
  CHECK((*view.intents)[1].state == DurableIntentState::BlockedDefinitionChanged);
  CHECK((*view.intents)[2].state == DurableIntentState::BlockedDefinitionChanged);
  CHECK((*view.intents)[3].state == DurableIntentState::Queued);
  const unsigned reopened_reads = persistent_fake.read_calls;
  const unsigned reopened_writes = persistent_fake.write_calls;
  CHECK(reopened.update() == MOD_OK);
  CHECK(persistent_fake.read_calls == reopened_reads);
  CHECK(persistent_fake.write_calls == reopened_writes);
  CHECK(reopened.unregister_provider(provider_context, reopened_handle) == MOD_OK);
  CHECK(reopened.shutdown() == MOD_OK);

  auto fail_closed = [&](PersistentStorageResult read_result,
                         PersistentStorageResult write_result) {
    prepare_direct_runtime();
    persistent_fake.read_result = read_result;
    persistent_fake.write_result = write_result;
    RuntimeCore failing(&host_service, &disc_service, &http_service,
                        &persistent_fake.service, &secret_fake.service, core_context);
    CHECK(failing.initialize() == MOD_OK);
    std::uint64_t failing_handle = 0;
    CHECK(failing.register_provider(provider_context, &desc, &failing_handle) == MOD_OK);
    {
      std::lock_guard<std::mutex> lock(failing.orchestrator_->mutex_);
      failing.orchestrator_->mapping_statuses_ = {
          MappingDefinitionStatus::Matched, MappingDefinitionStatus::Matched,
          MappingDefinitionStatus::Matched, MappingDefinitionStatus::Matched};
    }
    CHECK(!activate_via_runtime_update(failing, {}));
    CHECK(failing.public_state(failing.session_.snapshot().state) == RA_SESSION_BLOCKED);
    CHECK(!failing.intent_store_);
    CHECK(!failing.intent_identity_);
    CHECK(!failing.intents_ready_generation_);
    RaFactSubmission unavailable = RA_FACT_SUBMISSION_INIT;
    CHECK(failing.submit_fact(provider_context, failing_handle, &unavailable) == MOD_UNAVAILABLE);
    CHECK(failing.shutdown() == MOD_OK);
    persistent_fake.read_result = PERSISTENT_STORAGE_OK;
    persistent_fake.write_result = PERSISTENT_STORAGE_OK;
  };
  fail_closed(PERSISTENT_STORAGE_CORRUPT, PERSISTENT_STORAGE_OK);
  fail_closed(PERSISTENT_STORAGE_IO_ERROR, PERSISTENT_STORAGE_OK);
  fail_closed(PERSISTENT_STORAGE_OK, PERSISTENT_STORAGE_IO_ERROR);

  account_secret_storage_fake_destroy(&secret_fake);
  catalog_persistent_storage_fake_destroy(&persistent_fake);
}

void test_runtime_login_ui() {
  std::cerr << "running captured runtime login UI\n";
  prepare_direct_runtime();
  auto& fake = FakeUi::instance();
  fake.reset();
  account_secret_storage_fake_init(&secret_fake, core_context);
  CHECK(catalog_persistent_storage_fake_init(&persistent_fake, core_context));

  auto expect_ui_init_failure = [&](UiService service) {
    FakeHost::instance().watcher = nullptr;
    FakeHost::instance().watcher_data = nullptr;
    RuntimeCore invalid(&host_service, &disc_service, &http_service,
                        &persistent_fake.service, &secret_fake.service, core_context, &service);
    CHECK(invalid.initialize() == MOD_UNAVAILABLE);
    CHECK(FakeHost::instance().watcher == nullptr);
  };

  auto expect_ui_init_success = [&](UiService service) {
    FakeHost::instance().watcher = nullptr;
    FakeHost::instance().watcher_data = nullptr;
    RuntimeCore compatible(&host_service, &disc_service, &http_service,
                           &persistent_fake.service, &secret_fake.service, core_context, &service);
    CHECK(compatible.initialize() == MOD_OK);
    CHECK(FakeHost::instance().watcher != nullptr);
    CHECK(compatible.shutdown() == MOD_OK);
    CHECK(FakeHost::instance().watcher == nullptr);
  };

  UiService invalid_ui = fake.service;
  invalid_ui.header.struct_size =
      offsetof(UiService, elem_set_rml) + sizeof(UiService::elem_set_rml) - 1;
  expect_ui_init_success(invalid_ui);
  invalid_ui = fake.service;
  ++invalid_ui.header.major_version;
  expect_ui_init_failure(invalid_ui);
  invalid_ui = fake.service;
  invalid_ui.header.minor_version = UI_SERVICE_MINOR - 1;
  FakeHost::instance().watcher = nullptr;
  FakeHost::instance().watcher_data = nullptr;
  RuntimeCore old_ui(&host_service, &disc_service, &http_service,
                     &persistent_fake.service, &secret_fake.service, core_context, &invalid_ui);
  CHECK(old_ui.initialize() == MOD_OK);
  CHECK(old_ui.shutdown() == MOD_OK);
  invalid_ui = fake.service;
  invalid_ui.pane_add_control = nullptr;
  expect_ui_init_failure(invalid_ui);
  fake.register_result = MOD_ERROR;
  expect_ui_init_failure(fake.service);
  fake.reset();

  RuntimeCore runtime(&host_service, &disc_service, &http_service,
                      &persistent_fake.service, &secret_fake.service, core_context,
                      &fake.service);
  CHECK(runtime.initialize() == MOD_OK);
  CHECK(fake.register_count == 1);
  CHECK(fake.panel.struct_size == sizeof(UiModsPanelDesc));
  CHECK(fake.panel.build != nullptr);
  CHECK(fake.panel.update != nullptr);
  CHECK(fake.build(other_context, 1) == MOD_UNAVAILABLE);
  CHECK(fake.build(core_context, 0) == MOD_UNAVAILABLE);
  fake.fail_text_call = 2;
  CHECK(fake.build(core_context, 1) == MOD_ERROR);
  CHECK(runtime.login_status_ == 0);
  CHECK(runtime.session_status_ == 0);
  fake.fail_text_call = 0;
  fake.controls.clear();
  fake.text.clear();
  fake.texts.clear();
  fake.handles.clear();
  CHECK(fake.build(core_context, 1) == MOD_OK);
  CHECK(fake.controls.size() == 3);
  CHECK(fake.controls[0].kind == UI_CONTROL_STRING);
  CHECK(fake.controls[0].get && fake.controls[0].set);
  CHECK(fake.controls[0].binding == UI_BINDING_CALLBACKS);
  CHECK(fake.controls[0].max_length == AccountRecord::kUsernameMax);
  CHECK(fake.controls[1].kind == UI_CONTROL_SECRET);
  CHECK(fake.controls[1].get == nullptr && fake.controls[1].set);
  CHECK(fake.controls[1].binding == UI_BINDING_CALLBACKS);
  CHECK(fake.controls[1].config_var == 0);
  CHECK(fake.controls[1].max_length == AccountRecord::kUsernameMax);
  CHECK(fake.controls[2].kind == UI_CONTROL_BUTTON);
  CHECK(fake.controls[2].on_pressed && fake.controls[2].is_disabled);
  CHECK(fake.texts.size() == 2);
  CHECK(fake.texts[0] == "Not signed in");
  CHECK(fake.texts[1] == "RA session: Waiting for disc");
  CHECK(runtime.login_status_ != 0);
  CHECK(runtime.session_status_ != 0);
  CHECK(runtime.login_status_ != runtime.session_status_);

  struct SessionStatusCase {
    SessionState state;
    const char* text;
  };
  const SessionStatusCase session_status_cases[] = {
      {SessionState::Disabled, "RA session: Disabled"},
      {SessionState::WaitingForDisc, "RA session: Waiting for disc"},
      {SessionState::HashingDisc, "RA session: Hashing disc"},
      {SessionState::UnsupportedDisc, "RA session: Unsupported disc"},
      {SessionState::NeedsAuthentication, "RA session: Needs authentication"},
      {SessionState::Authenticating, "RA session: Authenticating"},
      {SessionState::FetchingCatalog, "RA session: Fetching catalog"},
      {SessionState::StartingSession, "RA session: Starting session"},
      {SessionState::Active, "RA session: Active"},
      {SessionState::OfflineActive, "RA session: Offline active"},
      {SessionState::ShuttingDown, "RA session: Shutting down"},
  };
  CHECK(fake.update(other_context) == MOD_UNAVAILABLE);
  for (const auto& status_case : session_status_cases) {
    runtime.session_.state_ = status_case.state;
    fake.status.clear();
    CHECK(fake.update(core_context) == MOD_OK);
    CHECK(fake.status == status_case.text);
    CHECK(std::strcmp(runtime.session_status_text_, status_case.text) == 0);
    CHECK(std::strcmp(runtime.login_status_text_, "Not signed in") == 0);
  }
  const RuntimeCore::BlockStage block_stages[] = {
      RuntimeCore::BlockStage::ProviderConfiguration,
      RuntimeCore::BlockStage::CatalogSubmit,
      RuntimeCore::BlockStage::CatalogResponse,
      RuntimeCore::BlockStage::StartSessionSubmit,
      RuntimeCore::BlockStage::StartSessionResponse,
      RuntimeCore::BlockStage::ActiveSessionReconciliation,
  };
  const char* block_stage_labels[] = {
      "RA session: Blocked (provider/configuration)",
      "RA session: Blocked (catalog submit)",
      "RA session: Blocked (catalog response)",
      "RA session: Blocked (start-session submit)",
      "RA session: Blocked (start-session response)",
      "RA session: Blocked (active-session reconciliation)",
  };
  for (std::size_t index = 0; index < std::size(block_stages); ++index) {
    runtime.block_stage_ = block_stages[index];
    runtime.session_.state_ = SessionState::Blocked;
    fake.status.clear();
    CHECK(fake.update(core_context) == MOD_OK);
    CHECK(fake.status == block_stage_labels[index]);
    CHECK(std::strcmp(runtime.session_status_text_, block_stage_labels[index]) == 0);
  }
  runtime.session_.state_ = static_cast<SessionState>(255);
  CHECK(fake.update(core_context) == MOD_OK);
  CHECK(fake.status == "RA session: Blocked");
  runtime.session_.state_ = SessionState::WaitingForDisc;

  const char* hashes[] = {"0d02d0c796d09d6df9109ffba0dca877"};
  RaProviderDesc matching = descriptor(hashes, 1);
  std::uint64_t handle = 0;
  CHECK(runtime.register_provider(provider_context, &matching, &handle) == MOD_OK);
  std::memcpy(runtime.game_hash_, hashes[0], 33);
  runtime.disc_generation_ = FakeDisc::instance().info.generation;
  runtime.logical_size_ = FakeDisc::instance().info.logical_size;
  std::memcpy(runtime.disc_id_, FakeDisc::instance().info.game_id, sizeof(runtime.disc_id_));
  runtime.session_.state_ = SessionState::NeedsAuthentication;
  FakeHttp::instance().pending.clear();

  auto password_cleared = [&] {
    return std::all_of(std::begin(runtime.login_password_), std::end(runtime.login_password_),
                       [](char value) { return value == '\0'; });
  };
  UiControlValue value = UI_CONTROL_VALUE_INIT;
  value.string_value = "user";
  fake.controls[0].set(core_context, fake.controls[0].user_data, &value);
  UiControlValue username_out = UI_CONTROL_VALUE_INIT;
  fake.controls[0].get(core_context, fake.controls[0].user_data, &username_out);
  CHECK(std::strcmp(username_out.string_value, "user") == 0);

  value.string_value = "keep";
  fake.controls[1].set(core_context, fake.controls[1].user_data, &value);
  fake.controls[1].set(other_context, fake.controls[1].user_data, &value);
  CHECK(std::strcmp(runtime.login_password_, "keep") == 0);
  std::thread wrong_thread([&] {
    UiControlValue wrong = UI_CONTROL_VALUE_INIT;
    wrong.string_value = "wrong-thread";
    fake.controls[1].set(core_context, fake.controls[1].user_data, &wrong);
  });
  wrong_thread.join();
  CHECK(std::strcmp(runtime.login_password_, "keep") == 0);
  fake.controls[1].set(core_context, fake.controls[1].user_data, nullptr);
  CHECK(password_cleared());
  std::string oversized(AccountRecord::kUsernameMax + 1, 'x');
  value.string_value = oversized.c_str();
  fake.controls[1].set(core_context, fake.controls[1].user_data, &value);
  CHECK(password_cleared());

  auto submit_login = [&](const char* username, const char* password) {
    value.string_value = username;
    fake.controls[0].set(core_context, fake.controls[0].user_data, &value);
    value.string_value = password;
    fake.controls[1].set(core_context, fake.controls[1].user_data, &value);
    const std::size_t index = FakeHttp::instance().pending.size();
    CHECK(!fake.controls[2].is_disabled(core_context, fake.controls[2].user_data));
    fake.controls[2].on_pressed(core_context, fake.controls[2].user_data);
    CHECK(FakeHttp::instance().pending.size() == index + 1);
    CHECK(dusk::ra::core::protocol::valid_login_post_data(
        FakeHttp::instance().pending[index].body));
    CHECK(FakeHttp::instance().pending[index].body.find("&t=") == std::string::npos);
    CHECK(password_cleared());
    fake.controls[2].on_pressed(core_context, fake.controls[2].user_data);
    CHECK(FakeHttp::instance().pending.size() == index + 1);
    return index;
  };

  const unsigned initial_puts = secret_fake.put_calls;
  std::size_t request_index = submit_login("user", "rejected-value");
  FakeHttp::instance().deliver(request_index, HTTP_RESULT_OK, 200,
      "{\"Success\":false,\"Error\":\"Rejected\"}");
  CHECK(runtime.update() == MOD_OK);
  CHECK(secret_fake.put_calls == initial_puts);
  CHECK(std::strcmp(runtime.login_status_text_, "Sign-in rejected") == 0);
  AccountView account_view;
  CHECK(runtime.account_->view(&account_view) == AccountStateResult::NotFound);

  fake.controls.clear();
  fake.text.clear();
  fake.texts.clear();
  fake.handles.clear();
  CHECK(fake.build(core_context, 2) == MOD_OK);
  CHECK(fake.texts.size() == 2);
  CHECK(fake.texts[0] == "Sign-in rejected");
  CHECK(fake.texts[1] == "RA session: Needs authentication");
  CHECK(fake.controls.size() == 3);

  runtime.session_.state_ = SessionState::WaitingForDisc;
  value.string_value = "user";
  fake.controls[0].set(core_context, fake.controls[0].user_data, &value);
  value.string_value = "waiting-disc-password";
  fake.controls[1].set(core_context, fake.controls[1].user_data, &value);
  CHECK(!fake.controls[2].is_disabled(core_context, fake.controls[2].user_data));
  fake.controls[1].set(core_context, fake.controls[1].user_data, nullptr);
  runtime.session_.state_ = SessionState::NeedsAuthentication;

  request_index = submit_login("user", "unavailable-value");
  FakeHttp::instance().deliver(request_index, HTTP_RESULT_UNAVAILABLE, 0, "");
  CHECK(runtime.update() == MOD_OK);
  CHECK(secret_fake.put_calls == initial_puts);
  CHECK(std::strcmp(runtime.login_status_text_, "Network unavailable") == 0);

  request_index = submit_login("user", "malformed-value");
  FakeHttp::instance().deliver(request_index, HTTP_RESULT_OK, 200, "{");
  CHECK(runtime.update() == MOD_OK);
  CHECK(secret_fake.put_calls == initial_puts);
  CHECK(runtime.account_->view(&account_view) == AccountStateResult::NotFound);

  secret_fake.put_result = SECRET_STORAGE_IO_ERROR;
  request_index = submit_login("user", "storage-value");
  const std::size_t before_storage_failure = FakeHttp::instance().pending.size();
  FakeHttp::instance().deliver(request_index, HTTP_RESULT_OK, 200,
      "{\"Success\":true,\"User\":\"user\",\"Token\":\"t\"}");
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.size() == before_storage_failure);
  CHECK(runtime.account_->view(&account_view) == AccountStateResult::NotFound);
  CHECK(std::strcmp(runtime.login_status_text_, "Sign-in storage failed") == 0);
  secret_fake.put_result = SECRET_STORAGE_OK;

  request_index = submit_login("user", "accepted-value");
  const std::size_t before_success = FakeHttp::instance().pending.size();
  FakeHttp::instance().deliver(request_index, HTTP_RESULT_OK, 200,
      "{\"Success\":true,\"User\":\"user\",\"Token\":\"t\"}");
  CHECK(runtime.update() == MOD_OK);
  CHECK(FakeHttp::instance().pending.size() == before_success + 1);
  CHECK(dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      FakeHttp::instance().pending.back().body));
  CHECK(runtime.account_->view(&account_view) == AccountStateResult::Ok);
  CHECK(account_view.username_size == 4);
  CHECK(std::memcmp(account_view.username, "user", 4) == 0);
  CHECK(std::strcmp(runtime.login_status_text_, "Signed in") == 0);

  runtime.session_.state_ = SessionState::NeedsAuthentication;
  request_index = submit_login("other", "state-change-value");
  runtime.session_.state_ = SessionState::FetchingCatalog;
  const unsigned puts_before_state_change = secret_fake.put_calls;
  FakeHttp::instance().deliver(request_index, HTTP_RESULT_OK, 200,
      "{\"Success\":true,\"User\":\"other\",\"Token\":\"other-token\"}");
  CHECK(runtime.update() == MOD_OK);
  CHECK(secret_fake.put_calls == puts_before_state_change);
  CHECK(runtime.account_->view(&account_view) == AccountStateResult::Ok);
  CHECK(std::memcmp(account_view.username, "user", 4) == 0);
  CHECK(std::strcmp(runtime.login_status_text_, "Sign-in unavailable") == 0);

  runtime.session_.state_ = SessionState::Active;
  value.string_value = "other";
  fake.controls[0].set(core_context, fake.controls[0].user_data, &value);
  value.string_value = "active-value";
  fake.controls[1].set(core_context, fake.controls[1].user_data, &value);
  const std::size_t before_active_press = FakeHttp::instance().pending.size();
  CHECK(fake.controls[2].is_disabled(core_context, fake.controls[2].user_data));
  fake.controls[2].on_pressed(core_context, fake.controls[2].user_data);
  CHECK(FakeHttp::instance().pending.size() == before_active_press);
  runtime.session_.state_ = SessionState::OfflineActive;
  CHECK(fake.controls[2].is_disabled(core_context, fake.controls[2].user_data));

  runtime.session_.state_ = SessionState::NeedsAuthentication;
  runtime.login_generation_ = 100;
  runtime.login_in_flight_ = true;
  {
    std::lock_guard<std::mutex> lock(runtime.completion_mutex_);
    runtime.accepted_login_generation_ = 100;
    runtime.login_completion_.reset();
  }
  dusk::ra::core::LoginTransportCompletion stale;
  stale.generation = 99;
  stale.result = dusk::ra::core::LoginTransportResult::Success;
  runtime.post_login_completion(std::move(stale));
  {
    std::lock_guard<std::mutex> lock(runtime.completion_mutex_);
    CHECK(!runtime.login_completion_);
  }
  dusk::ra::core::LoginTransportCompletion exact;
  exact.generation = 100;
  exact.result = dusk::ra::core::LoginTransportResult::Failed;
  runtime.post_login_completion(std::move(exact));
  dusk::ra::core::LoginTransportCompletion duplicate;
  duplicate.generation = 100;
  duplicate.result = dusk::ra::core::LoginTransportResult::Success;
  runtime.post_login_completion(std::move(duplicate));
  {
    std::lock_guard<std::mutex> lock(runtime.completion_mutex_);
    CHECK(runtime.login_completion_.has_value());
    CHECK(runtime.login_completion_->result == dusk::ra::core::LoginTransportResult::Failed);
  }
  CHECK(runtime.update() == MOD_OK);
  CHECK(std::strcmp(runtime.login_status_text_, "Sign-in response failed") == 0);

  runtime.session_.state_ = SessionState::NeedsAuthentication;
  request_index = submit_login("late", "detach-value");
  const unsigned puts_before_detach = secret_fake.put_calls;
  runtime.on_lifecycle(core_context, provider_context, MOD_LIFECYCLE_DETACHED);
  FakeHttp::instance().deliver(request_index, HTTP_RESULT_OK, 200,
      "{\"Success\":true,\"User\":\"late\",\"Token\":\"late-token\"}");
  CHECK(runtime.update() == MOD_OK);
  CHECK(secret_fake.put_calls == puts_before_detach);
  CHECK(!runtime.provider_);
  CHECK(fake.controls[2].is_disabled(core_context, fake.controls[2].user_data));
  CHECK(runtime.shutdown() == MOD_OK);

  prepare_direct_runtime();
  fake.reset();
  FakeHttp::instance().reset();
  RuntimeCore shutdown_runtime(&host_service, &disc_service, &http_service,
                               &persistent_fake.service, &secret_fake.service, core_context,
                               &fake.service);
  CHECK(shutdown_runtime.initialize() == MOD_OK);
  CHECK(fake.build(core_context, 3) == MOD_OK);
  handle = 0;
  CHECK(shutdown_runtime.register_provider(provider_context, &matching, &handle) == MOD_OK);
  std::memcpy(shutdown_runtime.game_hash_, hashes[0], 33);
  shutdown_runtime.session_.state_ = SessionState::NeedsAuthentication;
  shutdown_runtime.login_generation_ = std::numeric_limits<std::uint64_t>::max();
  value.string_value = "shutdown";
  fake.controls[0].set(core_context, fake.controls[0].user_data, &value);
  value.string_value = "max-value";
  fake.controls[1].set(core_context, fake.controls[1].user_data, &value);
  fake.controls[2].on_pressed(core_context, fake.controls[2].user_data);
  CHECK(FakeHttp::instance().pending.empty());
  CHECK(shutdown_runtime.login_generation_ == std::numeric_limits<std::uint64_t>::max());
  CHECK(std::all_of(std::begin(shutdown_runtime.login_password_),
                    std::end(shutdown_runtime.login_password_),
                    [](char item) { return item == '\0'; }));
  CHECK(!shutdown_runtime.forced_blocked_);
  shutdown_runtime.login_generation_ = 0;
  value.string_value = "shutdown";
  fake.controls[0].set(core_context, fake.controls[0].user_data, &value);
  value.string_value = "shutdown-value";
  fake.controls[1].set(core_context, fake.controls[1].user_data, &value);
  fake.controls[2].on_pressed(core_context, fake.controls[2].user_data);
  CHECK(FakeHttp::instance().pending.size() == 1);
  const unsigned puts_before_shutdown = secret_fake.put_calls;
  CHECK(shutdown_runtime.shutdown() == MOD_OK);
  FakeHttp::instance().deliver(0, HTTP_RESULT_OK, 200,
      "{\"Success\":true,\"User\":\"shutdown\",\"Token\":\"shutdown-token\"}");
  CHECK(secret_fake.put_calls == puts_before_shutdown);
  {
    std::lock_guard<std::mutex> lock(shutdown_runtime.completion_mutex_);
    CHECK(!shutdown_runtime.login_completion_);
    CHECK(shutdown_runtime.accepted_login_generation_ == 0);
  }

  account_secret_storage_fake_destroy(&secret_fake);
  catalog_persistent_storage_fake_destroy(&persistent_fake);
}

void test_file_storage_fallback() {
  std::cerr << "running file storage fallback self-check\n";
  const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
  file_storage_test_dir =
      (std::filesystem::temp_directory_path() /
       ("dusklight-ra-file-storage-" + std::to_string(suffix))).string();
  std::error_code cleanup_error;
  std::filesystem::remove_all(file_storage_test_dir, cleanup_error);

  HostService fallback_host = host_service;
  fallback_host.mod_dir = file_storage_mod_dir;
  {
    FileStorage storage(&fallback_host, core_context);
    CHECK(storage.ready());
    const auto* persistent = storage.persistent_service();
    const auto* secret = storage.secret_service();
    const std::string persistent_value = "cached-account";
    const std::string secret_value = "session-token";

    CHECK(persistent->write(core_context, "account/session", persistent_value.data(),
                            persistent_value.size()) == PERSISTENT_STORAGE_OK);
    ResourceBuffer persistent_buffer = RESOURCE_BUFFER_INIT;
    CHECK(persistent->read(core_context, "account/session", &persistent_buffer) ==
          PERSISTENT_STORAGE_OK);
    CHECK(persistent_buffer.size == persistent_value.size());
    CHECK(std::memcmp(persistent_buffer.data, persistent_value.data(), persistent_value.size()) ==
          0);
    persistent->free(core_context, &persistent_buffer);
    CHECK(persistent_buffer.data == nullptr && persistent_buffer.size == 0);
    CHECK(persistent->write(core_context, "../escape", "x", 1) ==
          PERSISTENT_STORAGE_INVALID_ARGUMENT);

    CHECK(secret->put(core_context, "token", secret_value.data(), secret_value.size()) ==
          SECRET_STORAGE_OK);
    ResourceBuffer secret_buffer = RESOURCE_BUFFER_INIT;
    CHECK(secret->get(core_context, "token", &secret_buffer) == SECRET_STORAGE_OK);
    CHECK(secret_buffer.size == secret_value.size());
    CHECK(std::memcmp(secret_buffer.data, secret_value.data(), secret_value.size()) == 0);
    secret->free(core_context, &secret_buffer);
    CHECK(secret_buffer.data == nullptr && secret_buffer.size == 0);
    CHECK(secret->put(core_context, "../escape", "x", 1) == SECRET_STORAGE_INVALID_ARGUMENT);

    CHECK(persistent->remove(core_context, "account/session") == PERSISTENT_STORAGE_OK);
    ResourceBuffer missing = RESOURCE_BUFFER_INIT;
    CHECK(persistent->read(core_context, "account/session", &missing) ==
          PERSISTENT_STORAGE_NOT_FOUND);
    CHECK(persistent->remove(core_context, "account/session") == PERSISTENT_STORAGE_NOT_FOUND);
  }
  std::filesystem::remove_all(file_storage_test_dir, cleanup_error);
  CHECK(!cleanup_error);
}

}  // namespace

int main() {
  test_abi_and_validation();
  test_hash_runtime();
  test_disc_results_and_lifecycle();
  test_generation_and_lifecycle();
  test_active_disc_state_polling();
  test_completion_ownership();
  test_stale_provider_epoch();
  test_fail_closed_disc_inputs();
  test_shutdown_join();
  test_exhaustion_fail_closed();
  test_all_tp_mappings_live_ready();
  test_submit_fact_runtime();
  test_runtime_award_scheduler();
  test_runtime_update_lifecycle_reconciliation();
  test_runtime_login_ui();
  test_file_storage_fallback();
  if (failures != 0) {
    std::cerr << "ra-core runtime shell tests failed: " << failures << '\n';
    return 1;
  }
  std::cout << "ra-core runtime shell tests: passed\n";
  return 0;
}
