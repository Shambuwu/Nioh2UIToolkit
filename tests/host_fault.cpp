#include "n2module.h"
#include "n2ui.hpp"

namespace {
uint32_t fault = 0;
#ifdef N2_FAULT_PROVIDER
bool ready = false;
unsigned owners = 0;
unsigned queries = 0;
N2Result attach(const N2Mod*, N2Owner* owner) {
    if (!ready || !owner || *owner) return N2_INVALID;
    if (fault == 18) { *owner = 77; throw 18; }
    *owner = fault == 6 ? 1 : ++owners;
    return N2_OK;
}
N2Result detach(N2Owner owner) {
    if (fault == 14) throw 14;
    if (fault == 1) return N2_FAILURE;
    return owner ? N2_OK : N2_INVALID;
}
const N2Api api{N2UI_VERSION, sizeof(N2Api), attach, detach};
N2Api malformed{};
#endif
}

N2_ENTRY void N2_CALL n2_test_fault_v1(uint32_t value) { fault = value; }

#ifdef N2_FAULT_PROVIDER
N2_ENTRY N2Result N2_CALL n2_ready_v1() {
    if (fault == 11) throw 11;
    if (fault == 3 || ready) return N2_BUSY;
    ready = true;
    return N2_OK;
}
N2_ENTRY N2Result N2_CALL n2_provider_query(uint32_t version, uint32_t size,
                                          const N2Api** out) {
    if (!out) return N2_INVALID;
    *out = nullptr;
    ++queries;
    if (fault == 12) throw 12;
    if (fault == 19) return N2_BUSY;
    if (fault == 17 && queries > 1) throw 17;
    if (!ready || version != N2UI_VERSION || size != sizeof(N2Api)) return N2_VERSION;
    if (fault == 4 || fault == 5 || fault == 16) return N2_OK;
    if (fault >= 7 && fault <= 10) {
        malformed = api;
        if (fault == 7) ++malformed.version;
        if (fault == 8) --malformed.size;
        if (fault == 9) malformed.attach = nullptr;
        if (fault == 10) malformed.detach = nullptr;
        *out = &malformed;
    } else *out = &api;
    return N2_OK;
}
N2_ENTRY N2Result N2_CALL n2_shutdown_v1() {
    if (fault == 15 || fault == 16) throw 15;
    if (fault == 2 || fault == 5) return N2_FAILURE;
    ready = false;
    return N2_OK;
}
#else
N2_ENTRY N2Result N2_CALL n2_start_v1(N2Query query, N2Owner* owner) {
    if (!query || !owner) return N2_INVALID;
    if (fault == 13) { *owner = 42; throw 13; }
    if (fault == 1) return N2_OK; // Violates the success/owner contract.
    if (fault == 2) { *owner = 42; return N2_FAILURE; }
    const N2Mod mod{"test.fault", 0, nullptr};
    return n2ui::connect(query, mod, *owner);
}
#endif
