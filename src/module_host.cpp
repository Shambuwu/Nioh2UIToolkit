#include "n2host.hpp"
#include "loader_snapshot.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace n2host {
namespace {
// Foreign exports must not throw across the C ABI. A compatible C++ runtime
// can still propagate an exception; contain it at the host boundary and
// quarantine rather than continuing with unknown module state.
template<class F>
bool invoke(N2Result& result, F call) noexcept {
    try { result = call(); return true; }
    catch (...) { result = N2_FAILURE; return false; }
}

template<class T>
T symbol(ModuleHandle module, const char* name) noexcept {
#ifdef _WIN32
    return reinterpret_cast<T>(GetProcAddress(static_cast<HMODULE>(module), name));
#else
    return reinterpret_cast<T>(dlsym(module, name));
#endif
}
}

N2Result ModuleHost::start_from_loader(ModuleHandle loader) noexcept {
    if (phase_ != Phase::idle) return N2_BUSY;
    if (!loader) return N2_INVALID;
    const auto query = symbol<detail::LoaderQuery>(
        loader, "NiohNativeModLoader_GetLoadedModulesV1");
    if (!query) return N2_VERSION;

    try {
        detail::LoaderCount count = 0;
        const auto status = query(nullptr, 0, &count);
        if (status == detail::loader_pending) return N2_BUSY;
        if (status != detail::loader_ok) return N2_FAILURE;
        if (count > detail::max_loader_modules) return N2_INVALID;

        std::vector<detail::LoaderModule> native(count);
        detail::LoaderCount copied = 0;
        if (query(native.empty() ? nullptr : native.data(), count, &copied) !=
                detail::loader_ok || copied != count)
            return N2_FAILURE;

        std::vector<ModuleHandle> handles;
        handles.reserve(count);
        for (auto module : native) {
            if (!module) return N2_INVALID;
            handles.push_back(static_cast<void*>(module));
        }
        // start() validates duplicate handles and discovers the provider before
        // calling any mod. The loader retains ownership of every handle.
        const auto result = start(handles.empty() ? nullptr : handles.data(), handles.size());
        // A provider can report busy after startup has begun. That is not a
        // pending loader scan: the host is closed or quarantined and cannot
        // safely retry this startup.
        return result == N2_BUSY && phase_ != Phase::idle ? N2_FAILURE : result;
    } catch (...) {
        // A malformed export or allocation failure must not start the host.
        return N2_FAILURE;
    }
}

N2Result ModuleHost::start(const ModuleHandle* modules, std::size_t count) noexcept {
    if (phase_ != Phase::idle) return N2_BUSY;
    if (count && !modules) return N2_INVALID;

    // Complete discovery and allocation before invoking any module.
    N2Query query = nullptr;
    N2Phase ready = nullptr, shutdown = nullptr;
    std::vector<Entry> plan;
    try {
        plan.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            if (!modules[i]) return N2_INVALID;
            for (std::size_t j = 0; j < i; ++j)
                if (modules[i] == modules[j]) return N2_DUPLICATE;
            const auto candidate = symbol<N2Query>(modules[i], "n2_provider_query");
            const auto start = symbol<N2Start>(modules[i], "n2_start_v1");
            if (candidate) {
                if (query) return N2_DUPLICATE;
                if (start) return N2_INVALID;
                query = candidate;
                ready = symbol<N2Phase>(modules[i], "n2_ready_v1");
                shutdown = symbol<N2Phase>(modules[i], "n2_shutdown_v1");
                if (!ready || !shutdown) return N2_VERSION;
            } else if (start) {
                plan.push_back({{i, N2_BUSY}, start, 0});
            }
        }
    } catch (...) { return N2_FAILURE; }
    if (!query) return N2_MISSING;

    thread_ = std::this_thread::get_id();
    phase_ = Phase::starting;
    shutdown_ = shutdown;
    entries_.swap(plan);
    N2Result started;
    invoke(started, [&] { return ready(); });
    if (started != N2_OK) {
        // A provider that was not cold may belong to another host.
        phase_ = Phase::quarantined;
        return started;
    }

    const N2Api* api = nullptr;
    N2Result queried;
    if (!invoke(queried, [&] { return query(N2UI_VERSION, sizeof(N2Api), &api); })) {
        phase_ = Phase::quarantined;
        return N2_FAILURE;
    }
    if (queried != N2_OK || !api || api->version != N2UI_VERSION ||
        api->size != sizeof(N2Api) || !api->attach || !api->detach) {
        N2Result stopped;
        invoke(stopped, [&] { return shutdown_(); });
        phase_ = stopped == N2_OK ? Phase::closed : Phase::quarantined;
        if (stopped == N2_OK) shutdown_ = nullptr;
        return queried != N2_OK ? queried : N2_VERSION;
    }
    api_ = api;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        auto& e = entries_[i];
        if (!invoke(e.report.result, [&] { return e.start(query, &e.owner); })) {
            phase_ = Phase::quarantined;
            return N2_FAILURE;
        }
        if ((e.report.result == N2_OK) != (e.owner != 0)) {
            phase_ = Phase::quarantined;
            return N2_FAILURE;
        }
        if (e.owner) {
            for (std::size_t j = 0; j < i; ++j) {
                if (entries_[j].owner == e.owner) {
                    phase_ = Phase::quarantined;
                    return N2_FAILURE;
                }
            }
        }
    }
    phase_ = Phase::running;
    return N2_OK;
}

N2Result ModuleHost::stop() noexcept {
    if (phase_ == Phase::closed) return N2_OK;
    if (phase_ != Phase::running || std::this_thread::get_id() != thread_)
        return N2_BUSY;
    // Block reentrant calls during module callbacks.
    phase_ = Phase::stopping;
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        if (!it->owner) continue;
        N2Result result;
        invoke(result, [&] { return api_->detach(it->owner); });
        if (result != N2_OK) {
            phase_ = Phase::quarantined;
            return result;
        }
        it->owner = 0;
    }
    N2Result result;
    invoke(result, [&] { return shutdown_(); });
    if (result != N2_OK) {
        phase_ = Phase::quarantined;
        return result;
    }
    api_ = nullptr;
    shutdown_ = nullptr;
    phase_ = Phase::closed;
    return N2_OK;
}

bool ModuleHost::consumer(std::size_t index, ConsumerReport& out) const noexcept {
    if (index >= entries_.size()) return false;
    out = entries_[index].report;
    return true;
}

}
