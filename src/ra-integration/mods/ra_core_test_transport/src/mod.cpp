#include "ra/award_service.h"
#include "../../ra_core/src/runtime_core.hpp"
#include "../../ra_core/src/transport_endpoint.hpp"

#include "mods/service.hpp"
#include "mods/svc/disc.h"
#include "mods/svc/host.h"
#include "mods/svc/http.h"
#include "mods/svc/persistent_storage.h"
#include "mods/svc/secret_storage.h"
#include "mods/svc/ui.h"

#include <cstddef>
#include <cstring>
#include <memory>
#include <new>

DEFINE_MOD();
IMPORT_SERVICE(HostService, svc_host);
IMPORT_SERVICE(DiscService, svc_disc);
IMPORT_SERVICE(PersistentStorageService, svc_persistent);
IMPORT_SERVICE_VERSION(UiService, svc_ui, 1);

namespace {

bool allowed_test_url(const char* url, std::size_t size) noexcept {
  return size >= 7 && std::memcmp(url, "mock://", 7) == 0;
}

ModResult fake_http_begin(ModContext*, const HttpRequestDesc* request, HttpCompletionFn,
                          void*, HttpRequestHandle*) {
  if (!request || !request->url || !allowed_test_url(request->url, request->url_size))
    return MOD_INVALID_ARGUMENT;
  return MOD_UNAVAILABLE;
}

ModResult fake_http_cancel(ModContext*, HttpRequestHandle) { return MOD_UNAVAILABLE; }

HttpService fake_http{
    SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
    fake_http_begin, fake_http_cancel};

SecretStorageResult fake_secret_get(ModContext*, const char*, ResourceBuffer* out) {
  if (out) *out = RESOURCE_BUFFER_INIT;
  return SECRET_STORAGE_NOT_FOUND;
}
void fake_secret_free(ModContext*, ResourceBuffer*) {}
SecretStorageResult fake_secret_put(ModContext*, const char*, const void*, size_t) {
  return SECRET_STORAGE_UNAVAILABLE;
}
SecretStorageResult fake_secret_remove(ModContext*, const char*) {
  return SECRET_STORAGE_UNAVAILABLE;
}

SecretStorageService fake_secret{
    SERVICE_HEADER(SecretStorageService, SECRET_STORAGE_SERVICE_MAJOR,
                   SECRET_STORAGE_SERVICE_MINOR),
    fake_secret_get, fake_secret_free, fake_secret_put, fake_secret_remove};

std::unique_ptr<dusk::ra::core::RuntimeCore> runtime;

ModResult build_test_panel(ModContext* context, UiElementHandle pane, void*, ModError*) {
  return svc_ui->pane_add_text(context, pane, "TEST TRANSPORT", nullptr);
}

ModResult register_provider(ModContext* context, const RaProviderDesc* descriptor,
                            std::uint64_t* out_handle) {
  if (!runtime) {
    if (out_handle) *out_handle = RA_AWARD_INVALID_HANDLE;
    return MOD_UNAVAILABLE;
  }
  return runtime->register_provider(context, descriptor, out_handle);
}
ModResult unregister_provider(ModContext* context, std::uint64_t handle) {
  return runtime ? runtime->unregister_provider(context, handle) : MOD_UNAVAILABLE;
}
ModResult get_state(ModContext* context, std::uint64_t handle, RaProviderState* out_state) {
  return runtime ? runtime->get_state(context, handle, out_state) : MOD_UNAVAILABLE;
}
ModResult submit_fact(ModContext* context, uint64_t handle, const RaFactSubmission* fact) noexcept {
  return runtime ? runtime->submit_fact(context, handle, fact) : MOD_UNAVAILABLE;
}

RaAwardService award_service{
    SERVICE_HEADER(RaAwardService, RA_AWARD_SERVICE_MAJOR, RA_AWARD_SERVICE_MINOR),
    register_provider, unregister_provider, get_state, submit_fact};

}  // namespace

EXPORT_SERVICE(award_service);

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError*) {
  if (runtime || !svc_ui) return MOD_UNAVAILABLE;
  dusk::ra::core::protocol::set_transport_endpoint_for_test("mock://ra");
  try {
    runtime = std::make_unique<dusk::ra::core::RuntimeCore>(
        svc_host, svc_disc, &fake_http, svc_persistent, &fake_secret, mod_ctx, svc_ui);
  } catch (const std::bad_alloc&) {
    return MOD_ERROR;
  }
  const ModResult result = runtime->initialize();
  if (result != MOD_OK) runtime.reset();
  if (result == MOD_OK) {
    UiModsPanelDesc panel = UI_MODS_PANEL_DESC_INIT;
    panel.build = build_test_panel;
    if (svc_ui->register_mods_panel(mod_ctx, &panel) != MOD_OK) {
      runtime->shutdown();
      runtime.reset();
      return MOD_UNAVAILABLE;
    }
  }
  return result;
}

MOD_EXPORT ModResult mod_update(ModError*) {
  return runtime ? runtime->update() : MOD_UNAVAILABLE;
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
  if (!runtime) return MOD_UNAVAILABLE;
  const ModResult result = runtime->shutdown();
  runtime.reset();
  return result;
}

}
