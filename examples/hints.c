#include "n2ui.h"
#include <stddef.h>

static void changed(void *ctx, uint32_t value) {
    *(uint32_t *)ctx = value;
}

N2Result hints_start(N2Query query, N2Owner *owner, uint32_t *enabled) {
    const N2Api *api = NULL;
    N2Result result = query(N2UI_VERSION, sizeof(N2Api), &api);
    if (result != N2_OK) return result;
    N2Element toggle = {"mode", "Show hints", N2_TOGGLE, *enabled, 0, NULL, changed, enabled};
    N2Page page = {"main", "Hints", 1, &toggle};
    N2Mod mod = {"demo.hints", 1, &page};
    return api->attach(&mod, owner);
}
