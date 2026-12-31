#include "n2ui.h"
#include <stddef.h>

static void changed(void *ctx, uint32_t value) {
    *(uint32_t *)ctx = value;
}

N2Result hints_start(N2Query query, N2Owner *owner, uint32_t *enabled) {
    if (!query || !owner || !enabled || *owner) return N2_INVALID;
    const N2Api *api = NULL;
    N2Result result = query(N2UI_VERSION, sizeof(N2Api), &api);
    if (result != N2_OK) return result;
    if (!api || api->version != N2UI_VERSION || api->size != sizeof(N2Api) ||
        !api->attach || !api->detach) return N2_VERSION;
    N2Element toggle = {"mode", "Show hints", N2_TOGGLE, *enabled, 0, NULL, changed, enabled};
    N2Page page = {"main", "Hints", 1, &toggle};
    N2Mod mod = {"demo.hints", 1, &page};
    return api->attach(&mod, owner);
}

#ifdef N2_MODULE
#include "n2module.h"
static uint32_t enabled;
N2_ENTRY N2Result N2_CALL n2_start_v1(N2Query query, N2Owner *out) {
    return hints_start(query, out, &enabled);
}
N2_ENTRY uint32_t N2_CALL test_hints(void) { return enabled; }
#endif
