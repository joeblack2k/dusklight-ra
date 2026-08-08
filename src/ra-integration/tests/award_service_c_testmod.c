#include "ra/award_service.h"

#include <stdint.h>

int award_service_c_testmod_call(const RaAwardService* service, ModContext* context,
    const RaProviderDesc* descriptor, uint64_t* out_handle, RaProviderState* out_state) {
    if (service == NULL || service->header.struct_size < RA_AWARD_SERVICE_V1_SIZE ||
        service->header.major_version != RA_AWARD_SERVICE_MAJOR ||
        service->register_provider == NULL || service->unregister_provider == NULL ||
        service->get_state == NULL ||
        !SERVICE_HAS(service, RaAwardService, submit_fact) || service->submit_fact == NULL)
        return 0;

    struct RaAwardServiceV1 {
        ServiceHeader header;
        ModResult (*register_provider)(
            ModContext*, const RaProviderDesc*, uint64_t*);
        ModResult (*unregister_provider)(ModContext*, uint64_t);
        ModResult (*get_state)(ModContext*, uint64_t, RaProviderState*);
    } v1 = {
        {RA_AWARD_SERVICE_V1_SIZE, RA_AWARD_SERVICE_MAJOR, RA_AWARD_SERVICE_MINOR},
        service->register_provider, service->unregister_provider, service->get_state};
    if (v1.register_provider(context, descriptor, out_handle) != MOD_OK)
        return 0;
    if (v1.get_state(context, *out_handle, out_state) != MOD_OK)
        return 0;
    return v1.unregister_provider(context, *out_handle) == MOD_OK;
}
