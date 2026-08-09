#include "ra/award_service.h"
#include "runtime_core.hpp"

#include "mods/service.hpp"
#include "mods/svc/disc.h"
#include "mods/svc/host.h"
#include "mods/svc/log.h"
#include "mods/svc/ui.h"

#include <memory>
#include <new>

DEFINE_MOD();
IMPORT_SERVICE_VERSION(HostService, svc_host, 0);
IMPORT_OPTIONAL_SERVICE_VERSION(DiscService, svc_disc, 0);
IMPORT_OPTIONAL_SERVICE_VERSION(HttpService, svc_http, 0);
IMPORT_OPTIONAL_SERVICE_VERSION(PersistentStorageService, svc_persistent, 0);
IMPORT_OPTIONAL_SERVICE_VERSION(SecretStorageService, svc_secret, 0);
IMPORT_OPTIONAL_SERVICE_VERSION(UiService, svc_ui, 0);
IMPORT_OPTIONAL_SERVICE_VERSION(LogService, svc_log, 0);

namespace {

std::unique_ptr<dusk::ra::core::RuntimeCore> runtime;

ModResult register_provider(
    ModContext* context, const RaProviderDesc* descriptor, std::uint64_t* out_handle) {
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
  if (!runtime) {
    if (out_state && out_state->struct_size >= sizeof(RaProviderState)) {
      const std::uint32_t struct_size = out_state->struct_size;
      *out_state = RA_PROVIDER_STATE_INIT;
      out_state->struct_size = struct_size;
    }
    return MOD_UNAVAILABLE;
  }
  return runtime->get_state(context, handle, out_state);
}

ModResult submit_fact(ModContext* context, uint64_t handle, const RaFactSubmission* fact) noexcept {
  return runtime ? runtime->submit_fact(context, handle, fact) : MOD_UNAVAILABLE;
}

RaAwardService award_service{
    SERVICE_HEADER(RaAwardService, RA_AWARD_SERVICE_MAJOR, RA_AWARD_SERVICE_MINOR),
    register_provider,
    unregister_provider,
    get_state,
    submit_fact,
};

}  // namespace

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
EXPORT_DEFERRED_SERVICE(award_service, RA_AWARD_SERVICE_ID, RA_AWARD_SERVICE_MAJOR,
    RA_AWARD_SERVICE_MINOR);
#else
EXPORT_SERVICE(award_service);
#endif

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError*) {
  if (runtime) return MOD_CONFLICT;
  try {
    runtime = std::make_unique<dusk::ra::core::RuntimeCore>(
        svc_host, svc_disc, svc_http, svc_persistent, svc_secret, mod_ctx, svc_ui,
        svc_log);
  } catch (const std::bad_alloc&) {
    return MOD_ERROR;
  }
  const ModResult result = runtime->initialize();
  if (result != MOD_OK) {
    runtime.reset();
    return result;
  }
#if defined(__has_include) && __has_include(<mods/meta.hpp>)
  if (!svc_host || !SERVICE_HAS(svc_host, HostService, publish_service) ||
      !svc_host->publish_service(mod_ctx, RA_AWARD_SERVICE_ID, RA_AWARD_SERVICE_MAJOR,
          &award_service)) {
    runtime->shutdown();
    runtime.reset();
    return MOD_UNAVAILABLE;
  }
#endif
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
