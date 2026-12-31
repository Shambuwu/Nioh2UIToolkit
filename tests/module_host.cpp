#include "module.hpp"
#include "n2host.hpp"

#include <string>
#include <thread>
#include <vector>

using SetFault = void (N2_CALL *)(uint32_t);
using Probe = uint32_t (N2_CALL *)(void);

int main(int argc, char** argv) {
    CHECK(argc >= 3);
    const std::string scenario = argv[1];
    std::vector<Module> modules;
    modules.reserve(static_cast<std::size_t>(argc - 2));
    std::vector<n2host::ModuleHandle> handles;
    for (int i = 2; i < argc; ++i) {
        modules.emplace_back(argv[i]);
        CHECK(modules.back().handle);
        handles.push_back(static_cast<void*>(modules.back().handle));
    }
    n2host::ModuleHost host;
    CHECK(host.start(nullptr, 1) == N2_INVALID);
    CHECK(host.phase() == n2host::Phase::idle);
    n2host::ConsumerReport report;
    CHECK(!host.consumer(0, report));

    bool can_close = true;
    CHECK(host.start(nullptr, 0) == N2_MISSING);
    CHECK(host.phase() == n2host::Phase::idle);
    const n2host::ModuleHandle null_handle[] = {nullptr};
    CHECK(host.start(null_handle, 1) == N2_INVALID);
    if (scenario == "provider-only") {
        CHECK(host.start(handles.data(), handles.size()) == N2_OK);
        CHECK(host.consumer_count() == 0 && !host.consumer(0, report));
        CHECK(host.stop() == N2_OK && host.phase() == n2host::Phase::closed);
    } else if (scenario == "missing") {
        CHECK(host.start(handles.data(), handles.size()) == N2_MISSING);
        CHECK(host.phase() == n2host::Phase::idle);
    } else if (scenario == "duplicate") {
        CHECK(host.start(handles.data(), handles.size()) == N2_DUPLICATE);
        CHECK(host.phase() == n2host::Phase::idle);
    } else if (scenario == "incompatible") {
        CHECK(host.start(handles.data(), handles.size()) == N2_VERSION);
        CHECK(host.phase() == n2host::Phase::closed);
    } else if (scenario == "callback-failure") {
        CHECK(modules.size() == 3);
        can_close = false;
        CHECK(host.start(handles.data(), handles.size()) == N2_OK);
        using Event = N2Result (N2_CALL *)(N2Owner, const char*, const char*, uint32_t);
        auto event = modules[0].get<Event>("test_event");
        auto calls = modules[2].get<Probe>("n2_test_calls");
        CHECK(event && calls && calls() == 0);
        CHECK(event(2, "main", "apply", 0) == N2_FAILURE && calls() == 1);
        CHECK(event(2, "main", "apply", 0) == N2_FAILURE && calls() == 1);
        CHECK(event(1, "main", "mode", 1) == N2_OK);
        CHECK(host.stop() == N2_FAILURE && host.phase() == n2host::Phase::quarantined);
        CHECK(host.stop() == N2_BUSY);
    } else if (scenario == "throw-ready" || scenario == "throw-query" ||
               scenario == "throw-start" || scenario == "throw-detach" ||
               scenario == "throw-shutdown" || scenario == "throw-invalid-shutdown" ||
               scenario == "throw-consumer-query" || scenario == "throw-consumer-attach") {
        CHECK(modules.size() == 2);
        can_close = false;
        auto provider_fault = modules[0].get<SetFault>("n2_test_fault_v1");
        auto consumer_fault = modules[1].get<SetFault>("n2_test_fault_v1");
        CHECK(provider_fault && consumer_fault);
        if (scenario == "throw-ready") provider_fault(11);
        if (scenario == "throw-query") provider_fault(12);
        if (scenario == "throw-start") consumer_fault(13);
        if (scenario == "throw-detach") provider_fault(14);
        if (scenario == "throw-shutdown") provider_fault(15);
        if (scenario == "throw-invalid-shutdown") provider_fault(16);
        if (scenario == "throw-consumer-query") provider_fault(17);
        if (scenario == "throw-consumer-attach") provider_fault(18);
        const auto result = host.start(handles.data(), handles.size());
        if (scenario == "throw-detach" || scenario == "throw-shutdown") {
            CHECK(result == N2_OK);
            CHECK(host.stop() == N2_FAILURE);
        } else {
            CHECK(result == (scenario == "throw-invalid-shutdown" ? N2_VERSION : N2_FAILURE));
        }
        CHECK(host.phase() == n2host::Phase::quarantined);
        CHECK(host.stop() == N2_BUSY);
    } else if (scenario == "detach-failure" || scenario == "shutdown-failure" ||
               scenario == "ready-failure" || scenario == "bad-table" ||
               scenario == "bad-table-shutdown-failure" ||
               scenario == "malformed-empty" || scenario == "malformed-owner" ||
               scenario == "duplicate-owner" || scenario == "bad-version" ||
               scenario == "bad-size" || scenario == "bad-attach" || scenario == "bad-detach") {
        CHECK(modules.size() == (scenario == "duplicate-owner" ? 3u : 2u));
        auto provider_fault = modules[0].get<SetFault>("n2_test_fault_v1");
        auto consumer_fault = modules[1].get<SetFault>("n2_test_fault_v1");
        CHECK(provider_fault && consumer_fault);
        if (scenario == "detach-failure") provider_fault(1);
        if (scenario == "shutdown-failure") provider_fault(2);
        if (scenario == "ready-failure") provider_fault(3);
        if (scenario == "bad-table") provider_fault(4);
        if (scenario == "bad-table-shutdown-failure") provider_fault(5);
        if (scenario == "malformed-empty") consumer_fault(1);
        if (scenario == "malformed-owner") consumer_fault(2);
        if (scenario == "duplicate-owner") provider_fault(6);
        if (scenario == "bad-version") provider_fault(7);
        if (scenario == "bad-size") provider_fault(8);
        if (scenario == "bad-attach") provider_fault(9);
        if (scenario == "bad-detach") provider_fault(10);
        const auto result = host.start(handles.data(), handles.size());
        if (scenario == "bad-table" || scenario == "bad-version" ||
            scenario == "bad-size" || scenario == "bad-attach" || scenario == "bad-detach") {
            CHECK(result == N2_VERSION && host.phase() == n2host::Phase::closed);
        } else {
            can_close = false;
            if (scenario == "ready-failure") CHECK(result == N2_BUSY);
            else if (scenario == "bad-table-shutdown-failure") CHECK(result == N2_VERSION);
            else if (scenario == "malformed-empty" || scenario == "malformed-owner" ||
                     scenario == "duplicate-owner")
                CHECK(result == N2_FAILURE);
            else {
                CHECK(result == N2_OK && host.phase() == n2host::Phase::running);
                CHECK(host.stop() == N2_FAILURE);
            }
            CHECK(host.phase() == n2host::Phase::quarantined);
            CHECK(host.stop() == N2_BUSY);
        }
    } else {
        // The same handle twice must be rejected before provider startup.
        const n2host::ModuleHandle repeated[] = {handles[0], handles[0]};
        CHECK(host.start(repeated, 2) == N2_DUPLICATE);
        CHECK(host.phase() == n2host::Phase::idle);
        CHECK(host.start(handles.data(), handles.size()) == N2_OK);
        CHECK(host.phase() == n2host::Phase::running);
        CHECK(host.start(handles.data(), handles.size()) == N2_BUSY);
        const bool extra = scenario == "isolate" || scenario == "duplicate-consumer";
        CHECK(host.consumer_count() == (extra ? 3u : 2u));
        for (std::size_t i = 0; i < host.consumer_count(); ++i) {
            CHECK(host.consumer(i, report));
            CHECK(report.module_index < modules.size());
            const bool invalid = scenario == "isolate" && report.module_index == 1;
            const bool duplicate = scenario == "duplicate-consumer" && report.module_index == 2;
            CHECK(report.result == (invalid ? N2_INVALID : duplicate ? N2_DUPLICATE : N2_OK));
        }
        CHECK(!host.consumer(host.consumer_count(), report));
        // The test provider allocates consecutive owners only on successful attach.
        using Event = N2Result (N2_CALL *)(N2Owner, const char*, const char*, uint32_t);
        Event event = nullptr;
        for (auto& m : modules) {
            auto f = m.get<Event>("test_event");
            if (f) event = f;
        }
        CHECK(event);
        N2Owner owner = 0;
        for (std::size_t i = 0; i < host.consumer_count(); ++i) {
            CHECK(host.consumer(i, report));
            if (report.result != N2_OK) continue;
            ++owner;
            auto& m = modules[report.module_index];
            auto hints = m.get<Probe>("test_hints");
            auto palette = m.get<Probe>("test_palette");
            CHECK(bool(hints) != bool(palette));
            CHECK(event(owner, "main", "mode", 1) == N2_OK);
            if (hints) CHECK(hints() == 1);
            if (palette) {
                CHECK(palette() == 0);
                CHECK(event(owner, "main", "apply", 0) == N2_OK && palette() == 1);
            }
        }
        auto shutdown = static_cast<n2host::ModuleHandle>(nullptr);
        N2Phase stop_provider = nullptr;
        for (auto& m : modules) {
            auto f = m.get<N2Phase>("n2_shutdown_v1");
            if (f) { stop_provider = f; shutdown = static_cast<void*>(m.handle); }
        }
        CHECK(shutdown && stop_provider && stop_provider() == N2_BUSY);
        N2Result wrong_thread = N2_OK;
        std::thread other([&] { wrong_thread = host.stop(); });
        other.join();
        CHECK(wrong_thread == N2_BUSY && host.phase() == n2host::Phase::running);
        CHECK(host.stop() == N2_OK && host.phase() == n2host::Phase::closed);
        CHECK(event(1, "main", "mode", 0) == N2_BUSY);
        CHECK(host.stop() == N2_OK);
        CHECK(host.start(handles.data(), handles.size()) == N2_BUSY);
    }
    if (can_close)
        for (auto it = modules.rbegin(); it != modules.rend(); ++it) it->close();
}
