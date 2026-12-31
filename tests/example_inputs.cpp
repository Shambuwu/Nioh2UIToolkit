#include "module.hpp"
#include <initializer_list>

namespace {
enum class Reply { valid, failure, null_api, version, size, no_attach, no_detach };
Reply reply;
unsigned queries=0, attaches=0;

N2Result attach(const N2Mod* mod, N2Owner* owner) {
    ++attaches;
    CHECK(mod && mod->id && mod->pages && mod->count == 1);
    CHECK(owner && !*owner);
    *owner=17;
    return N2_OK;
}
N2Result detach(N2Owner) { return N2_OK; }

N2Result query(uint32_t version, uint32_t size, const N2Api** out) {
    ++queries;
    CHECK(version == N2UI_VERSION && size == sizeof(N2Api) && out);
    static N2Api api;
    api={N2UI_VERSION, sizeof(N2Api), attach, detach};
    *out=&api;
    switch (reply) {
    case Reply::valid: break;
    case Reply::failure: *out=nullptr; return N2_FAILURE;
    case Reply::null_api: *out=nullptr; break;
    case Reply::version: ++api.version; break;
    case Reply::size: --api.size; break;
    case Reply::no_attach: api.attach=nullptr; break;
    case Reply::no_detach: api.detach=nullptr; break;
    }
    return N2_OK;
}

void check_module(const char* path) {
    Module mod(path);
    CHECK(mod.handle);
    auto start=mod.get<N2Start>("n2_start_v1");
    CHECK(start);
    N2Owner owner=0;
    queries=attaches=0;
    reply=Reply::valid;
    CHECK(start(nullptr, &owner) == N2_INVALID && !owner);
    CHECK(start(query, nullptr) == N2_INVALID);
    owner=42;
    CHECK(start(query, &owner) == N2_INVALID && owner == 42);
    CHECK(!queries && !attaches);
    owner=0;
    for (auto r : {Reply::failure, Reply::null_api, Reply::version, Reply::size,
                   Reply::no_attach, Reply::no_detach}) {
        reply=r;
        const auto result=start(query, &owner);
        CHECK(result == (r == Reply::failure ? N2_FAILURE : N2_VERSION));
        CHECK(!owner && !attaches);
    }
    CHECK(queries == 6);
    reply=Reply::valid;
    CHECK(start(query, &owner) == N2_OK && owner == 17);
    CHECK(queries == 7 && attaches == 1);
    mod.close();
}
}

int main(int argc, char** argv) {
    CHECK(argc == 3);
    check_module(argv[1]);
    check_module(argv[2]);
}
