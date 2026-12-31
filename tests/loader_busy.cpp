#include "module.hpp"
#include "n2host.hpp"
#include "loader_snapshot.hpp"
#include <cstring>

using namespace n2host;
using namespace n2host::detail;
using Configure = void (N2_CALL *)(const LoaderModule*, LoaderCount, int);
using Calls = unsigned (N2_CALL *)();
using SetFault = void (N2_CALL *)(uint32_t);

int main(int argc, char** argv) {
    CHECK(argc == 4);
    const bool ready_busy = std::strcmp(argv[3], "ready") == 0;
    CHECK(ready_busy || std::strcmp(argv[3], "query") == 0);
    Module loader(argv[1]), provider(argv[2]);
    CHECK(loader.handle && provider.handle);
    auto configure=loader.get<Configure>("n2_test_loader_configure");
    auto calls=loader.get<Calls>("n2_test_loader_calls");
    auto fault=provider.get<SetFault>("n2_test_fault_v1");
    CHECK(configure && calls && fault);
    const LoaderModule modules[] = {provider.handle};
    configure(modules, 1, 0);
    fault(ready_busy ? 3 : 19);
    ModuleHost host;
    const auto result=host.start_from_loader(static_cast<void*>(loader.handle));
    CHECK(result == N2_FAILURE); // Provider busy is not a pending loader scan.
    CHECK(host.phase() == (ready_busy ? Phase::quarantined : Phase::closed));
    CHECK(calls() == 2);
    CHECK(host.start_from_loader(static_cast<void*>(loader.handle)) == N2_BUSY);
    CHECK(calls() == 2); // A used host must not query or restart.
    // The host may be quarantined: do not unload borrowed modules.
}
