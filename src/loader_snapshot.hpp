#pragma once
#include "n2module.h"
#include <cstdint>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace n2host::detail {
// ABI of NiohNativeModLoader_GetLoadedModulesV1, pinned to loader PR #1
// (0c3457aa481da3b428a04fe561b2a9af79e8e43a). No link-time dependency.
// The non-Windows types allow the same protocol to be tested on Linux.
#ifdef _WIN32
using LoaderModule = HMODULE;
using LoaderCount = DWORD;
using LoaderStatus = HRESULT;
#else
using LoaderModule = void*;
using LoaderCount = std::uint32_t;
using LoaderStatus = std::int32_t;
#endif
static_assert(sizeof(LoaderCount) == 4 && sizeof(LoaderStatus) == 4);
using LoaderQuery = LoaderStatus (N2_CALL *)(LoaderModule*, LoaderCount, LoaderCount*);
inline constexpr LoaderStatus loader_ok = 0;
inline constexpr LoaderStatus loader_pending = static_cast<LoaderStatus>(0x800703e5u);
inline constexpr LoaderStatus loader_insufficient = static_cast<LoaderStatus>(0x8007007au);
inline constexpr LoaderStatus loader_failure = static_cast<LoaderStatus>(0x80004005u);
// Bound allocation and the host's duplicate checks on a malformed export.
inline constexpr LoaderCount max_loader_modules = 4096;
}
