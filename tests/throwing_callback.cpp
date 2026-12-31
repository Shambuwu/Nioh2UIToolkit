#include "n2module.h"
#include "n2ui.hpp"

namespace {
uint32_t calls=0;
void fail_after_effect(void*, uint32_t) {
    ++calls;
    throw 7;
}
}

N2_ENTRY N2Result N2_CALL n2_start_v1(N2Query query, N2Owner* owner) {
    if (!owner) return N2_INVALID;
    const auto control=n2ui::button("apply","Apply",fail_after_effect,nullptr);
    const N2Page page{"main","Fault fixture",1,&control};
    return n2ui::connect(query,{"test.callback",1,&page},*owner);
}
N2_ENTRY uint32_t N2_CALL n2_test_calls() { return calls; }
