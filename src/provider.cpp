#include "n2module.h"
#include "service.hpp"

namespace {
enum class State { cold, ready, closed };
State state = State::cold;
}

N2_ENTRY N2Result N2_CALL n2_ready_v1() {
    if (state != State::cold) return N2_BUSY;
    state = State::ready;
    return N2_OK;
}

N2_ENTRY N2Result N2_CALL n2_provider_query(uint32_t version, uint32_t size,
                                            const N2Api **out) {
    if (!out) return N2_INVALID;
    *out = nullptr;
    if (state != State::ready) return N2_BUSY;
    return n2_query(version, size, out);
}

N2_ENTRY N2Result N2_CALL n2_shutdown_v1() {
    if (state != State::ready || !host::close_if_idle()) return N2_BUSY;
    state = State::closed;
    return N2_OK;
}

#ifdef N2_TEST_HOST
N2_ENTRY N2Result N2_CALL test_event(N2Owner owner, const char *page,
                                    const char *element, uint32_t value) {
    if (state != State::ready) return N2_BUSY;
    return host::dispatch(owner, page, element, value);
}
#endif
