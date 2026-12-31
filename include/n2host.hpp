#pragma once

#include "n2module.h"
#include <cstddef>
#include <thread>
#include <vector>

namespace n2host {

// The loader owns these already-loaded module handles. This host never unloads
// them. All calls must be serialized on the same designated host/UI thread.
using ModuleHandle = void*;
enum class Phase { idle, starting, running, stopping, closed, quarantined };

struct ConsumerReport {
    std::size_t module_index{};
    N2Result result{N2_BUSY};
};

class ModuleHost {
public:
    ModuleHost() = default;
    ModuleHost(const ModuleHost&) = delete;
    ModuleHost& operator=(const ModuleHost&) = delete;

    // Discover the provider before starting opt-in consumers, regardless of
    // load order. N2_OK means the provider is ready; inspect each report for
    // individual consumer failures. Call outside DllMain after the scan.
    [[nodiscard]] N2Result start(const ModuleHandle* modules, std::size_t count) noexcept;

    // Explicitly detach consumers in reverse order, then shut down the provider.
    // On uncertain ownership, quarantine and retain all modules for the process.
    [[nodiscard]] N2Result stop() noexcept;
    [[nodiscard]] Phase phase() const noexcept { return phase_; }
    [[nodiscard]] std::size_t consumer_count() const noexcept { return entries_.size(); }
    [[nodiscard]] bool consumer(std::size_t index, ConsumerReport& out) const noexcept;

private:
    struct Entry {
        ConsumerReport report;
        N2Start start{};
        N2Owner owner{};
    };
    Phase phase_{Phase::idle};
    std::thread::id thread_{};
    const N2Api* api_{};
    N2Phase shutdown_{};
    std::vector<Entry> entries_;
};

}
