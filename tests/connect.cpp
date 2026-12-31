#include "n2ui.hpp"

#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); \
} } while (0)

namespace {
unsigned queries = 0, attaches = 0;
N2Result query_result = N2_OK, attach_result = N2_OK;
bool provide_api = true;

N2Result attach(const N2Mod* mod, N2Owner* owner) {
    CHECK(mod && owner && !*owner);
    ++attaches;
    if (attach_result == N2_OK) *owner = 42;
    return attach_result;
}
N2Result detach(N2Owner) { return N2_OK; }
N2Api api{N2UI_VERSION, sizeof(N2Api), attach, detach};

N2Result query(uint32_t version, uint32_t size, const N2Api** out) {
    CHECK(version == N2UI_VERSION && size == sizeof(N2Api) && out);
    ++queries;
    *out = provide_api ? &api : nullptr;
    return query_result;
}
}

int main() {
    const N2Element element{"enabled", "Enabled", N2_TOGGLE, 0, 0, nullptr,
                            [](void*, uint32_t) {}, nullptr};
    const N2Page page{"main", "Main", 1, &element};
    const N2Mod mod{"test", 1, &page};
    N2Owner owner = 0;
    CHECK(n2ui::connect(nullptr, mod, owner) == N2_INVALID && !owner);
    owner = 7;
    CHECK(n2ui::connect(query, mod, owner) == N2_INVALID && owner == 7 && !queries);
    owner = 0;

    query_result = N2_BUSY;
    CHECK(n2ui::connect(query, mod, owner) == N2_BUSY && !owner && !attaches);
    query_result = N2_OK;
    provide_api = false;
    CHECK(n2ui::connect(query, mod, owner) == N2_VERSION && !owner && !attaches);
    provide_api = true;

    api.version = N2UI_VERSION + 1;
    CHECK(n2ui::connect(query, mod, owner) == N2_VERSION && !owner && !attaches);
    api.version = N2UI_VERSION;
    api.size = sizeof(N2Api) - 1;
    CHECK(n2ui::connect(query, mod, owner) == N2_VERSION && !owner && !attaches);
    api.size = sizeof(N2Api);
    api.attach = nullptr;
    CHECK(n2ui::connect(query, mod, owner) == N2_VERSION && !owner && !attaches);
    api.attach = attach;
    api.detach = nullptr;
    CHECK(n2ui::connect(query, mod, owner) == N2_VERSION && !owner && !attaches);
    api.detach = detach;

    attach_result = N2_FAILURE;
    CHECK(n2ui::connect(query, mod, owner) == N2_FAILURE && !owner && attaches == 1);
    attach_result = N2_OK;
    CHECK(n2ui::connect(query, mod, owner) == N2_OK && owner == 42 && attaches == 2);
    CHECK(queries == 8);
}
