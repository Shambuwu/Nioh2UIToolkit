# Nioh2UIToolkit

Experimental shared registration service for future native Nioh 2 menus.
This build runs entirely in a test host. No game backend, loader adapter,
native controls, menu injection, tabs or existing-menu extensions exist yet.
Do not install the sample libraries in a game.

## Build and run

Use CMake 3.20+, a C11 compiler and C++17. Target x64 with default ABI packing.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The consumers test calls the start functions of two independently linked
shared libraries. Hints uses C and Palette uses the C++ helpers. Both receive
the same query function from the host. The host simulates input and checks
external state. The contracts test exercises the service directly.
Only the host links n2service. Consumers need only n2sdk.

## ABI v1

- Pass N2UI_VERSION and sizeof(N2Api) to the supplied query. Both must match
  exactly. Keep v1 layouts frozen. Future incompatible layouts need a new version.
- Serialize calls on one host thread. Initialize each owner to zero. Attach
  all pages at once. Failure leaves the owner and live registry unchanged.
- IDs use 1–64 bytes from [a-z0-9._-]. Mods are unique globally, pages within
  mods and controls within pages. Views use lexical ID order. Supply valid
  NUL-terminated strings. Titles, labels and options take 1–256 bytes each.
  Callers provide UTF-8. Encoding is unchecked.
- Use 1–64 pages and 1–128 controls per page. Toggles accept 0/1, buttons
  accept 0, choices use zero-based indices into 2–64 options. Only choices
  take an options pointer and count. The service copies descriptors and text.
- Each accepted event invokes the callback once before updating the model.
  Callbacks must return normally. Nested mutation returns N2_BUSY. Keep code
  and context alive until successful detach. Pass only your own handle to
  detach, then clear it. Handles prevent stale routing within one service
  lifetime. Trusted in-process consumers share the same privileges.
- Host snapshots copy display data without callbacks. Request only live
  owners (unknown handles throw std::out_of_range). The test host tracks
  owners explicitly. Persistence and automatic unloading are out of scope.

## Loader integration proposal

[Loader source](https://github.com/Shambuwu/NiohNativeModLoader/blob/ab7d42620ed1e7bf81c14118430c9a9adf8d8501/dinput8/dllmain.cpp)
selects the first lowercase .dll in each immediate mods subdirectory and
calls LoadLibraryW after a delay. There is no ordered initialization,
service handoff, widget API or explicit consumer shutdown in that loop.
Its README names Nioh3.exe. Verify Nioh 2 separately.

Use one DLL per directory. A future optional post-scan loader phase could
collect successful modules, resolve the provider first, then deliver its
query to opt-in consumers on the designated thread outside DllMain.
Skip absent or incompatible providers. Test reversed load order, failed
loads and duplicate starts in a Windows harness. Before controlled unload,
stop events, close views, detach consumers while contexts are live, then
release the provider last. Without a shutdown contract keep modules loaded
for the process lifetime. Never depend on detach notifications for UI work.

## First native proof (future, authorized offline tests only)

1. Establish a stock System menu baseline for one identified build. Record
   open, selection, confirm, back, close, reopen and scene transitions.
   Verify the UI thread, owner, creation/destruction pairing, focus routing
   and event lifetime independently. Stop if any prerequisite is unknown.
2. On that build only, create one extra native Mods row under System using
   verified native lifecycle operations. Require stock styling and focus,
   exactly one action per confirm, and restoration of the previous focus
   on Back. Reject a relabelled stock row or an overlay as evidence.
3. Open one shared native page populated by both demos. Check each option,
   toggle and button against callback counts and model state with keyboard
   and controller. Detach one owner while focused and verify focus recovery.
4. Repeat 50 open/back/close cycles and a scene transition. Require balanced
   create/destroy counts, no duplicate rows, no stale callbacks and unchanged
   stock navigation after disabling. Fail closed on unknown builds. Keep
   evidence private. Consider tabs and extending other menus only after this.
