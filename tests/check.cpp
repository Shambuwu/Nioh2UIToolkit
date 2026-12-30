#include "service.hpp"
#include <cstdio>
#include <cstdlib>
using host::dispatch;
extern "C" N2Result hints_start(N2Query, N2Owner *, uint32_t *);
extern "C" N2Result palette_start(N2Query, N2Owner *, uint32_t *);

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)
const N2Api *api;
N2Owner a, b;

void demo() {
    uint32_t hints = 0, palette[2]{};
    CHECK(hints_start(n2_query, &a, &hints) == N2_OK);
    CHECK(palette_start(n2_query, &b, palette) == N2_OK);
    CHECK(a && b && a != b);
    auto model = host::snapshot(b);
    CHECK(model.page_order.at(0) == "main");
    CHECK(model.pages.at("main").control_order.at(0) == "mode");
    CHECK(model.pages.at("main").control_order.at(1) == "apply");
    CHECK(model.pages.at("main").controls.at("mode").choices.at(1) == "Gold");
    CHECK(dispatch(a, "main", "mode", 1) == N2_OK && hints && !palette[0]);
    CHECK(dispatch(b, "main", "mode", 2) == N2_INVALID && !palette[0]);
    CHECK(dispatch(b, "main", "mode", 1) == N2_OK && palette[0] && !palette[1]);
    CHECK(api->detach(a) == N2_OK);
    CHECK(dispatch(a, "main", "mode", 0) == N2_MISSING && hints);
    CHECK(dispatch(b, "main", "apply", 1) == N2_INVALID && !palette[1]);
    CHECK(dispatch(b, "main", "apply", 0) == N2_OK && palette[1]);
    CHECK(api->detach(b) == N2_OK);
}

void contracts() {
    N2Element items[2] = {{"x", "Test", N2_TOGGLE, 0, 0, nullptr,
        [](void *, uint32_t) {
            CHECK(api->detach(a) == N2_BUSY);
            CHECK(dispatch(a, "p", "x", 0) == N2_BUSY);
        }, nullptr}, {}};
    items[1] = items[0];
    N2Page pages[] = {{"p", "One", 1, items}, {"q", "Two", 2, items}};
    N2Mod mod{"test", 2, pages};
    CHECK(api->attach(nullptr, &a) == N2_INVALID);
    CHECK(api->attach(&mod, &a) == N2_DUPLICATE && !a);
    items[1].id = "y";
    items[1].initial = 2;
    CHECK(api->attach(&mod, &a) == N2_INVALID && !a);
    items[1].initial = 0;
    pages[1].id = "p";
    CHECK(api->attach(&mod, &a) == N2_DUPLICATE && !a);
    pages[1].id = "q";
    CHECK(api->attach(&mod, &a) == N2_OK);
    CHECK(api->attach(&mod, &b) == N2_DUPLICATE && !b);
    CHECK(dispatch(a, "p", "y", 1) == N2_MISSING);
    CHECK(dispatch(a, "p", "x", 1) == N2_OK);
    CHECK(host::snapshot(a).pages.at("p").controls.at("x").value == 1);
    CHECK(api->detach(a) == N2_OK && api->detach(a) == N2_MISSING);
    CHECK(api->attach(&mod, &b) == N2_OK && a != b);
    CHECK(dispatch(a, "p", "x", 0) == N2_MISSING);
    CHECK(api->detach(b) == N2_OK);
}

int main(int argc, char **) {
    CHECK(n2_query(2, sizeof(N2Api), &api) == N2_VERSION && !api);
    CHECK(n2_query(1, 0, &api) == N2_VERSION && !api);
    CHECK(n2_query(1, sizeof(N2Api), &api) == N2_OK && api);
    if (argc > 1) demo();
    else contracts();
}
