#include "n2ui.hpp"

extern "C" N2Result palette_start(N2Query query, N2Owner *owner, uint32_t *selected) {
    if (!owner || !selected) return N2_INVALID;
    const char *names[] = {"Blue", "Gold"};
    N2Element controls[] = {
        n2ui::choice("mode", "Accent", names, *selected, [](void *ctx, uint32_t value) {
            *static_cast<uint32_t *>(ctx) = value;
        }, selected),
        n2ui::button("apply", "Apply", [](void *ctx, uint32_t) {
            auto state = static_cast<uint32_t *>(ctx);
            state[1] = state[0];
        }, selected)
    };
    N2Page page{"main", "Palette", 2, controls};
    return n2ui::connect(query, {"demo.palette", 1, &page}, *owner);
}

#ifdef N2_MODULE
#include "n2module.h"
static uint32_t colors[2];
N2_ENTRY N2Result N2_CALL n2_start_v1(N2Query query, N2Owner *out) {
    return palette_start(query, out, colors);
}
N2_ENTRY uint32_t N2_CALL test_palette() { return colors[1]; }
#endif
