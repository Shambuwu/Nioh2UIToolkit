#pragma once
#include <cstdint>

namespace host {
// Internal interface. All calls are serialized on the service's UI thread.
// The adapter allocates strictly increasing generations, including on pointer reuse.
struct Root {
    std::uint64_t generation;
    std::uintptr_t borrowed;
};
// switch_child is a permits() query only, never a system_row event.
enum class RowEvent { visible_tick, suspend, before_destroy, switch_child };
enum class RowResult { empty, pending, visible, hidden, refused, failed, uncertain };
enum class Preparation { waiting, ready, failed };

struct RowBackend {
    using Handle = std::uintptr_t;
    // True only during an authorized phase for this live root, with the
    // context guaranteed valid until the entire synchronous event returns.
    virtual bool permits(Root, RowEvent) noexcept = 0;
    // Transfer one exclusive hidden lease. Zero means no allocation remains.
    virtual Handle create_hidden(Root) noexcept = 0;
    // Must keep the lease hidden on all outcomes. Must validate placement and clipping before reporting ready.
    virtual Preparation prepare(Handle, const char* label) noexcept = 0;
    // True confirms the requested state. After a failed show the handle
    // must still accept an idempotent hide. A failed hide permanently
    // quarantines the handle, even if the effect may have taken place.
    virtual bool visibility(Handle, bool show) noexcept = 0;
    // Called only for a confirmed hidden lease. Must also accept a pending or partially prepared lease. False means
    // ownership cannot be established; never call again or unload the host.
    virtual bool release(Handle) noexcept = 0;
protected:
    ~RowBackend() = default;
};

// before_destroy must precede stock destruction or replacement, even when
// hidden. Detaching the last mod requires a final UI event before shutdown.
[[nodiscard]] RowResult system_row(RowBackend&, Root, RowEvent) noexcept;
}
