#pragma once
#include "n2ui.h"

namespace n2ui {
// Do not mark this noexcept: an incompatible provider may throw through a
// compatible C++ runtime. Let the module host contain that exception and
// quarantine the module instead of terminating before the host can react.
inline N2Result connect(N2Query query, const N2Mod &mod, N2Owner &owner) {
    if (!query || owner) return N2_INVALID;
    const N2Api *api = nullptr;
    auto result = query(N2UI_VERSION, sizeof(N2Api), &api);
    if (result != N2_OK) return result;
    // A provider must return the complete v1 table before it can be used.
    if (!api || api->version != N2UI_VERSION || api->size != sizeof(N2Api) ||
        !api->attach || !api->detach) return N2_VERSION;
    return api->attach(&mod, &owner);
}

inline N2Element button(const char *id, const char *label, N2Change fn, void *ctx) {
    return {id, label, N2_BUTTON, 0, 0, nullptr, fn, ctx};
}

template<uint32_t N>
N2Element choice(const char *id, const char *label, const char *const (&items)[N],
                 uint32_t index, N2Change fn, void *ctx) {
    return {id, label, N2_CHOICE, index, N, items, fn, ctx};
}
}
