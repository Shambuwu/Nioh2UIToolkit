# Nioh2UIToolkit

Experimental shared registration service for future native Nioh 2 menus.
The SDK and optional loader-side host bridge can be tested outside the game.
No native game backend, installed loader integration, native controls, menu
injection, tabs or existing-menu extensions exist yet.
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
Only the provider and direct test host link n2service. Consumers need only n2sdk.

## C++ example with two pages

[examples/multipage.cpp](examples/multipage.cpp) registers Hints and Alerts
in one `n2_start_v1` call. Each has a toggle, a choice and an Apply button.
Both pages use the same local control IDs and have their own callback context.
Apply prints that page's current settings to the host console.

```sh
cmake --build build --config Release --target demo_multipage
ctest --test-dir build -C Release -R '^example_multipage$' --output-on-failure
```

Build the host tests as above before running CTest. The standalone module
target also builds with `BUILD_TESTING=OFF`. The test loads the module,
calls its public entry point and drives both pages through the SDK test host.

For your own mod, choose a unique mod ID, give each page its own ID, and
pass an array of `N2Page` descriptors to `n2ui::connect`. The service copies
the descriptors during attachment. Keep callback state and module code alive
until the host closes any open page and successfully detaches the owner.

## ABI v1

- Pass N2UI_VERSION and sizeof(N2Api) to the supplied query. Both must match
  exactly. Keep v1 layouts frozen. Future incompatible layouts need a new version.
  The C++ connect helper also rejects a missing or incomplete provider table.
  It does not suppress exceptions from a misbehaving provider: when a
  compatible C++ runtime allows one to propagate, the module host can
  quarantine the module instead of terminating inside the helper.
- Serialize calls on one host thread. Initialize each owner to zero. Attach
  all pages at once. Failure leaves the owner and live registry unchanged.
- IDs use 1–64 bytes from [a-z0-9._-]. Mods are unique globally, pages within
  mods and controls within pages. Views preserve descriptor order. Supply valid
  NUL-terminated strings. Titles, labels and options take 1–256 bytes each.
  Callers provide UTF-8. Encoding is unchecked.
- Use 1–64 pages and 1–128 controls per page. Toggles accept 0/1, buttons
  accept 0, choices use zero-based indices into 2–64 options. Only choices
  take an options pointer and count. The service copies descriptors and text.
- Each accepted event invokes the callback once before updating the model.
  Callbacks must return normally. Nested mutation returns N2_BUSY. If a
  compatible C++ exception reaches the service, the owner is quarantined:
  its actions and pages are disabled and detach fails, so its code must stay
  loaded until process exit. Other owners may continue. A callback may have
  changed external state before throwing; the service does not retry it or
  commit the new value. This does not catch access violations or exceptions
  terminated by a noexcept boundary. Keep code and context alive until
  successful detach. Pass only your own handle to
  detach, then clear it. Handles prevent stale routing within one service
  lifetime. Trusted in-process consumers share the same privileges.
- Host snapshots copy display data without callbacks. Request only live
  owners (unknown handles throw std::out_of_range). The test host tracks
  owners explicitly. Persistence and automatic unloading are out of scope.

## System child pages (internal host)

Use `host::open_system_page(row, root, presenter, request)` only for a child
of the currently visible System row. The service checks the row backend,
root generation, borrowed identity and permission to use the visible row.
`open_page` creates an independent visit. Suspending the row leaves a child
visit open.

On the UI thread, stop incoming and queued input before sending
`before_destroy` for the exact live root. Keep both backends and the root
valid through the call. An authorized teardown closes the bound visit and
invalidates its ticket before releasing the row. The presenter must hide
without restoring focus to a departing root. Restore focus separately after
ordinary Back. Route page actions through `activate` with the visit ticket.

A refused event does not authorize cleanup. If the child cannot be confirmed
closed during teardown, the service blocks input and retains the row without
retrying the hide. On uncertainty keep backends and modules alive and stop
routing events. These rules rely on adapter-supplied lifetime guarantees.

### Switching an active page (internal host)

Call `switch_page(presenter, currentTicket, catalogueRequest)` on the host UI
thread with a different registered page and an unvisited request. Use the
presenter that owns the current visit. Requests may cross mod owners, even
when their local page IDs match. A System child keeps its parent even
while the row is suspended. An independent page stays independent. There is
no native tab rendering or input handling here.

For a bound visit, the row backend must authorize `RowEvent::switch_child`
through `permits` for the exact live root throughout hide and show. This is a
permission query only. Never send it to `system_row`. Stop queued input while
switching. Hide must leave the parent untouched and confirm removal of the old
view and all its references before show runs. Copy the new ticket during show.
Only route actions via `activate` with a committed ticket. Never retain references
to the arguments. Both backend operations must be synchronous and nonthrowing.

| SwitchResult | Host action |
|---|---|
| refused | No page operation ran. Check the request, current visit and lifecycle before proceeding. |
| unchanged | Hide confirmed no change. Keep the original visit. |
| switched | Use the fresh ticket for the new page. The previous ticket has expired. |
| closed | Hide committed and show confirmed no change. Both tickets are invalid. Return to the parent only when authorized. |
| uncertain | Stop input and keep the host and backends alive. The service blocks routing and retains the source owner on ambiguous hide or the destination owner on ambiguous show. Do not retry. |

Use `Effect::unchanged` only when the operation had no effect. Use
`Effect::unknown` whenever a partial change or outstanding reference is possible.
There is no automatic reopen after a committed hide.

## Loader integration proposal

The [v1.0.6 loader source](https://github.com/Shambuwu/NiohNativeModLoader/blob/v1.0.6/dinput8/dllmain.cpp)
uses the running executable's directory, not a Nioh3.exe filename check.
The loader README uses Nioh 3 as its setup example. One Nioh 2 test reported
a passive probe loaded with the matching v1.0.6 DLL, but its selection check
timed out. That is not proof of toolkit initialization or general compatibility.

The loader selects the first lowercase .dll in each immediate mods subdirectory.
It logs the attempt before calling LoadLibraryW and does not check the result.
Its startup display appears before the scan, so neither the display nor a
"Loading mod" log proves initialization. There is no ordered initialization,
service handoff, widget API or explicit consumer shutdown in that loop.

Use one DLL per directory and keep backups outside mods: renaming a folder
inside mods does not exclude it from scanning. The optional [host bridge](#loader-host-bridge)
accepts successful module handles after the scan, resolves the provider first,
then delivers its query to opt-in consumers on the designated thread outside
DllMain.
Skip absent or incompatible providers. Test reversed load order, failed
loads and duplicate starts in a Windows harness. Before controlled unload,
stop events, close views, detach consumers while contexts are live, then
release the provider last. For the first combined proof, report provider readiness
and each demo's successful registration before judging menu input. Without a
shutdown contract keep modules loaded
for the process lifetime. Never depend on detach notifications for UI work.

## Loader host bridge

The CMake target `n2host` implements the v1 post-scan handoff in
[`include/n2host.hpp`](include/n2host.hpp). It is a host-side library, not a
game UI backend. The [loader source change](https://github.com/Shambuwu/NiohNativeModLoader/pull/1)
adds an optional read-only export; the published v1.0.6 does not have it.
No game files or loader binaries are modified here.

Build and link `n2host` with a C++17 toolchain. On the designated host thread,
outside DllMain, pass the exact loader proxy module handle to
`ModuleHost::start_from_loader`. Do not resolve the proxy by basename if
another dinput8.dll may be loaded. The bridge queries the optional export
without loading or freeing any modules. It returns N2_BUSY with an idle host
while the scan is pending. Retry only in that case, later on the same thread;
do not block the loader thread. A used host is also busy but must not be
retried. If a provider reports busy after startup begins, the bridge returns
N2_FAILURE and the host is closed or quarantined. N2_VERSION means the loader
lacks the export; a bad snapshot fails closed. Snapshots over 4096 entries are
rejected. The caller must
establish the correct UI thread separately; this bridge does not discover it.
Keep the host and all modules alive for the entire registration lifetime.

Hosts that already own a verified list of successful handles may still call
`ModuleHost::start` directly.

```cpp
n2host::ModuleHost host; // keep alive until explicit shutdown
const N2Result result = host.start_from_loader(loader_proxy_handle);
if (result == N2_OK) {
    for (std::size_t i = 0; i < host.consumer_count(); ++i) {
        n2host::ConsumerReport report;
        if (host.consumer(i, report)) {
            // Report module_index and result to the loader's own log.
        }
    }
}
```

A successful start means the provider is ready, not that every consumer
registered or that a native menu exists. Inspect the individual reports.
Failed consumers with no owner are isolated. Missing/duplicate providers
are rejected before startup. Call `stop()` on the same thread after closing
active views and retiring any native rows; it detaches in reverse order
before provider shutdown.
Foreign exports must not throw across the C ABI. The host also catches C++
exceptions that reach it through a compatible runtime and quarantines the
module set. This does not contain access violations, process crashes, or
exceptions already terminated by a noexcept boundary.
If ownership is uncertain or shutdown fails, the host enters
`Phase::quarantined`: keep the modules and host alive until process exit.
The bridge never calls FreeLibrary. Even after a successful stop, unrelated
mod resources may still be active; only the loader can decide whether a
module is safe to unload. V1 start functions must only register their UI
and must not create resources requiring a separate shutdown callback.

The host bridge is tested with real dynamically loaded test modules on
Windows and Linux. It does not create, display, or navigate native Nioh UI.

The internal System focus model can also record a pointer hit during a stock
tick, but only after the adapter independently verifies the hit, the resulting
stock cursor/action pair, and no intervening keyboard or controller navigation.
It re-anchors confirmation once for that observed row; ambiguous, stale,
late or nested events block the tick. This is a synthetic contract, not proof
that Nioh supplies those observations or that an in-game row is interactive.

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

## Dynamic lifecycle in the synthetic host

The dynamic_host executable accepts a scenario and trusted module paths from
CTest. It loads them directly with dlopen (local scope) or LoadLibraryA
(ASCII test paths on Windows). It discovers exports after the scan. It has
no link-time dependency on the modules. It is an independent test host;
the production handoff is in `n2host`. The existing loader does not call
these exports. No work runs in DllMain.

1. Require exactly one module exporting n2_provider_query (N2Query).
   Resolve n2_ready_v1 and n2_shutdown_v1 (N2Phase). Call ready once,
   then check the query result, table version, size and function pointers.
   Readiness means the registry accepts registrations. No UI is implied.
2. Call each opt-in n2_start_v1 (N2Start) in scan order with a fresh zero
   handle. Each consumer owns its mod ID, callback code and static state.
   Successful start transfers responsibility for detaching that registration
   to the host. Failed starts must leave no live registration. These examples
   have no threads or external resources requiring a separate stop callback.
3. Stop input, detach in reverse start order, then release each consumer.
   If detach fails, keep its code loaded. Shutdown refuses live registrations.
   After successful shutdown discard all API pointers and release the provider
   last. A closed provider cannot restart. Never persist handles across loads.

The x64 ABI uses C linkage, default packing and the platform C calling
convention (__cdecl on Windows x64). Keep the original v1 table unchanged.
The synthetic event bridge and state probes are test-only. The production
scenario checks the regular provider without that bridge. The host is a
test harness with assertions for the known samples, not a general loader.

## System menu proof gates

Static inspection of one saved build found a table pairing UI names with
addresses in the executable section. It includes `UI::OpenCommonChoice2Item`
through `UI::OpenCommonChoice8Item`, `UI::GetLastCommonChoiceItem`,
`UI::IsOpenCommonChoice`, `UI::CloseCommonChoice`, and
`UI::SetCommonWindowInitCursor`. This suggests a stock choice-window route,
not a verified API for adding a System row. The sampled on-disk code could
not be decoded reliably, so signatures, ownership, focus and cleanup remain
unproven. Do not call these entries or infer their ABI from their names.

Changing an existing layout position demonstrates placement only. Keep the
stock System rows, bounds and focus sequence as a baseline. Do not infer
additional row capacity, text ownership, event routing or allocation from
a static edit. Keep the proof blocked until a supported way to create and
release a native row is independently demonstrated.

[Native Settings](https://github.com/justarandomguyintheinternet/CP77_nativeSettings)
illustrates separate path IDs, labels, ordered groups and callbacks.
Use those concepts as UX guidance. For the first Mods page, sort groups by
mod ID independently of load order, then use page_order and control_order.
Verify that identical local names route to distinct owners. Require the
Palette choice before Apply, readable longest labels at supported scales,
correct controller prompts, and focus returning to Mods on Back. Confirm
removal restores stock layout and navigation. No binary or widget
compatibility with another game is assumed.

### Next experiment — one extra focus stop

A reversible position edit establishes where the System list is drawn.
The missing evidence is whether a separately owned native row can receive
focus and confirmation without redirecting an existing action.
NiohModMenu uses an [auxiliary layout](https://github.com/SirinKaserine/Nioh2-EndlessDepths/blob/34b9f408ab9572bbaa176c023480246e71b367e5/Nioh2/NiohModMenu/Source/menu.hpp#L76-L96)
and a separate [page lifetime](https://github.com/SirinKaserine/Nioh2-EndlessDepths/blob/34b9f408ab9572bbaa176c023480246e71b367e5/Nioh2/NiohModMenu/Source/manager_page.hpp#L85-L107).
Those examples leave native focus ownership unproven for this project.

1. First require a verified native creation and release path with a distinct
   action identity. Without it, stop before any game change. No SDK changes
   are needed for this experiment.
2. In one authorized offline session, use one System context with two adjacent
   enabled rows A and B. Record A → B once. Insert only Mods between them.
   Require A → Mods → B → Mods using stock controller navigation, a native
   highlight and exactly one Mods confirmation with neither neighbor firing.
   A visible label skipped by focus fails the row test.
3. Only after that passes, bind the action to a disposable native child page
   titled Mods with one native Back action. Require Back to restore focus to
   Mods. Release both additions, reopen and verify A → B and the original
   row count. Keep only a private pass/fail trace. No overlays or game assets
   are needed in this repository.
