#include "ra/award_service.h"

#include <stdint.h>

int award_service_c_testmod_call(const RaAwardService* service, ModContext* context,
    const RaProviderDesc* descriptor, uint64_t* out_handle, RaProviderState* out_state) {
    if (service == NULL || service->header.struct_size != sizeof(RaAwardService) ||
        service->header.major_version != RA_AWARD_SERVICE_MAJOR ||
        service->header.minor_version != RA_AWARD_SERVICE_MINOR ||
        service->register_provider == NULL || service->unregister_provider == NULL ||
        service->get_state == NULL)
        return 0;

    if (service->register_provider(context, descriptor, out_handle) != MOD_OK)
        return 0;
    if (service->get_state(context, *out_handle, out_state) != MOD_OK)
        return 0;
    return service->unregister_provider(context, *out_handle) == MOD_OK;
}
