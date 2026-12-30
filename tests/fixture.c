#include "n2module.h"
#ifdef BAD_PROVIDER
N2_ENTRY N2Result N2_CALL n2_ready_v1(void) { return N2_OK; }
N2_ENTRY N2Result N2_CALL n2_shutdown_v1(void) { return N2_OK; }
N2_ENTRY N2Result N2_CALL n2_provider_query(uint32_t v, uint32_t size, const N2Api **out) {
    (void)v;
    (void)size;
    *out = 0;
    return N2_VERSION;
}
#else
N2_ENTRY N2Result N2_CALL n2_start_v1(N2Query query, N2Owner *out) {
    const N2Api *api = 0;
    N2Result result = query(N2UI_VERSION, sizeof(N2Api), &api);
    if (result != N2_OK) return result;
    const N2Mod invalid = {"demo.invalid", 0, 0};
    return api->attach(&invalid, out);
}
#endif
