#include "loader_snapshot.hpp"
#include <stdexcept>

using namespace n2host::detail;
static const LoaderModule* modules = nullptr;
static LoaderCount count = 0;
static int mode = 0;
static unsigned calls = 0;

N2_ENTRY void N2_CALL n2_test_loader_configure(
    const LoaderModule* data, LoaderCount size, int behavior) {
    modules = data;
    count = size;
    mode = behavior;
    calls = 0;
}
N2_ENTRY unsigned N2_CALL n2_test_loader_calls() { return calls; }

N2_ENTRY LoaderStatus N2_CALL NiohNativeModLoader_GetLoadedModulesV1(
    LoaderModule* out, LoaderCount capacity, LoaderCount* size) {
    ++calls;
    if (!size) return loader_failure;
    *size = 0;
    if (mode == 1) return loader_pending;
    if (mode == 2) return loader_failure;
    if (mode == 3) { *size = max_loader_modules + 1; return loader_ok; }
    if (mode == 6) throw std::runtime_error("test loader failure");
    if (mode == 9) return 1; // Not S_OK.
    if (!out && capacity == 0) { *size = count; return loader_ok; }
    if (mode == 4) { *size = count ? count - 1 : 1; return loader_ok; }
    if (mode == 5) { *size = count; return loader_insufficient; }
    if (!out || capacity < count) return loader_failure;
    for (LoaderCount i = 0; i < count; ++i) out[i] = modules[i];
    *size = count;
    return loader_ok;
}
