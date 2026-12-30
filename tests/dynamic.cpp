#include "n2module.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
using Probe = uint32_t (N2_CALL *)(void);
using Event = N2Result (N2_CALL *)(N2Owner, const char *, const char *, uint32_t);

struct Module {
#ifdef _WIN32
    HMODULE handle;
    explicit Module(const char *path) : handle(LoadLibraryA(path)) {}
    template<class T> T get(const char *key) {
        return reinterpret_cast<T>(GetProcAddress(handle, key));
    }
    void close() { CHECK(FreeLibrary(handle)); }
#else
    void *handle;
    explicit Module(const char *path) : handle(dlopen(path, RTLD_NOW | RTLD_LOCAL)) {}
    template<class T> T get(const char *key) {
        return reinterpret_cast<T>(dlsym(handle, key));
    }
    void close() { CHECK(dlclose(handle) == 0); }
#endif
    N2Owner owner = 0;
};

N2Result run(std::vector<Module> &modules, const std::string &scenario) {
    Module *provider = nullptr;
    for (auto &m : modules) {
        if (!m.get<N2Query>("n2_provider_query")) continue;
        if (provider) return N2_DUPLICATE;
        provider = &m;
    }
    if (!provider) return N2_MISSING;
    auto query = provider->get<N2Query>("n2_provider_query");
    auto ready = provider->get<N2Phase>("n2_ready_v1");
    auto stop = provider->get<N2Phase>("n2_shutdown_v1");
    if (!ready || !stop) return N2_VERSION;
    const N2Api *api = nullptr;
    CHECK(query(1, sizeof(N2Api), &api) != N2_OK && !api);
    CHECK(ready() == N2_OK);
    if (query(1, sizeof(N2Api), &api) != N2_OK || !api ||
        api->version != 1 || api->size != sizeof(N2Api) || !api->attach || !api->detach) {
        CHECK(stop() == N2_OK);
        return N2_VERSION;
    }
    CHECK(ready() == N2_BUSY);
    auto event = provider->get<Event>("test_event");
    CHECK(bool(event) == (scenario != "production"));
    int failed = 0, started = 0;
    for (auto &m : modules) {
        auto start = m.get<N2Start>("n2_start_v1");
        if (!start) continue;
        auto result = start(query, &m.owner);
        if (result != N2_OK) {
            CHECK(!m.owner && result == N2_INVALID);
            ++failed;
            continue;
        }
        CHECK(m.owner);
        ++started;
        N2Owner duplicate = 0;
        CHECK(start(query, &duplicate) == N2_DUPLICATE && !duplicate);
    }
    CHECK(started == 2 && failed == (scenario == "isolate"));
    CHECK(stop() == N2_BUSY);
    if (event) {
        Module *hints = nullptr, *palette = nullptr;
        for (auto &m : modules) {
            if (m.get<Probe>("test_hints")) hints = &m;
            if (m.get<Probe>("test_palette")) palette = &m;
        }
        CHECK(hints && palette);
        auto enabled = hints->get<Probe>("test_hints");
        auto applied = palette->get<Probe>("test_palette");
        CHECK(!enabled() && !applied());
        CHECK(event(hints->owner, "main", "mode", 1) == N2_OK && enabled());
        CHECK(event(palette->owner, "main", "mode", 1) == N2_OK && !applied());
        CHECK(event(palette->owner, "main", "apply", 0) == N2_OK && applied());
    }
    for (auto it = modules.rbegin(); it != modules.rend(); ++it) {
        if (&*it == provider) continue;
        if (it->owner) CHECK(api->detach(it->owner) == N2_OK);
        it->close();
        if (event && it->owner)
            CHECK(event(it->owner, "main", "mode", 0) == N2_MISSING);
    }
    CHECK(stop() == N2_OK);
    CHECK(api->detach(1) == N2_BUSY);
    CHECK(query(1, sizeof(N2Api), &api) == N2_BUSY && !api);
    provider->close();
    return N2_OK;
}

int main(int argc, char **argv) {
    CHECK(argc > 2);
    std::vector<Module> modules;
    for (int i = 2; i < argc; ++i) {
        modules.emplace_back(argv[i]);
        CHECK(modules.back().handle);
    }
    std::string scenario = argv[1];
    auto result = run(modules, scenario);
    if (result != N2_OK)
        for (auto &m : modules) m.close();
    if (scenario == "missing") CHECK(result == N2_MISSING);
    else if (scenario == "duplicate") CHECK(result == N2_DUPLICATE);
    else if (scenario == "incompatible") CHECK(result == N2_VERSION);
    else CHECK(result == N2_OK);
}
