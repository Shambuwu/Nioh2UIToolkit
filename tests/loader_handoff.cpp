#include "module.hpp"
#include "n2host.hpp"
#include "loader_snapshot.hpp"

using namespace n2host;
using namespace n2host::detail;
using Configure = void (N2_CALL *)(const LoaderModule*, LoaderCount, int);
using Calls = unsigned (N2_CALL *)();

int main(int argc, char** argv) {
    CHECK(argc == 6);
    Module loader(argv[1]), absent(argv[2]), provider(argv[3]),
           hints(argv[4]), palette(argv[5]);
    CHECK(loader.handle && absent.handle && provider.handle && hints.handle && palette.handle);
    auto configure = loader.get<Configure>("n2_test_loader_configure");
    auto calls = loader.get<Calls>("n2_test_loader_calls");
    CHECK(configure && calls);
    const LoaderModule modules[] = {palette.handle, provider.handle, hints.handle};
    ModuleHost host;
    CHECK(host.start_from_loader(nullptr) == N2_INVALID);
    CHECK(host.start_from_loader(static_cast<void*>(absent.handle)) == N2_VERSION);
    const auto loader_handle = static_cast<void*>(loader.handle);

    for (int mode : {1, 2, 3, 4, 5, 6, 9}) {
        configure(modules, 3, mode);
        const auto result = host.start_from_loader(loader_handle);
        CHECK(result == (mode == 1 ? N2_BUSY : mode == 3 ? N2_INVALID : N2_FAILURE));
        CHECK(host.phase() == Phase::idle);
    }
    configure(nullptr, 0, 0);
    CHECK(host.start_from_loader(loader_handle) == N2_MISSING);
    CHECK(host.phase() == Phase::idle && calls() == 2);

    const LoaderModule invalid[] = {provider.handle, nullptr};
    configure(invalid, 2, 0);
    CHECK(host.start_from_loader(loader_handle) == N2_INVALID);
    CHECK(host.phase() == Phase::idle);
    const LoaderModule duplicate[] = {provider.handle, provider.handle};
    configure(duplicate, 2, 0);
    CHECK(host.start_from_loader(loader_handle) == N2_DUPLICATE);
    CHECK(host.phase() == Phase::idle);

    configure(modules, 3, 0);
    CHECK(host.start_from_loader(loader_handle) == N2_OK);
    CHECK(calls() == 2 && host.phase() == Phase::running);
    CHECK(host.consumer_count() == 2);
    ConsumerReport report;
    CHECK(host.consumer(0, report) && report.module_index == 0 && report.result == N2_OK);
    CHECK(host.consumer(1, report) && report.module_index == 2 && report.result == N2_OK);
    CHECK(host.start_from_loader(loader_handle) == N2_BUSY && calls() == 2);
    CHECK(host.stop() == N2_OK && host.phase() == Phase::closed);
    // The host did not unload any borrowed module.
    CHECK(palette.get<N2Start>("n2_start_v1") && hints.get<N2Start>("n2_start_v1"));
    palette.close(); hints.close(); provider.close(); absent.close(); loader.close();
}
