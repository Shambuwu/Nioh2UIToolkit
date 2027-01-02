#include "menu_row.hpp"

namespace host {
namespace {
struct Lease {
    RowBackend* backend = nullptr;
    Root root{};
    RowBackend::Handle handle = 0;
    unsigned attempts = 0;
    bool shown = false;
    bool uncertain = false;
};
Lease row;
std::uint64_t retired = 0;

bool ensure_hidden() noexcept {
    if (!row.shown) return true;
    if (!row.backend->visibility(row.handle, false)) {
        row.uncertain = true;
        return false;
    }
    row.shown = false;
    return true;
}

RowResult dispose(bool failed) noexcept {
    if (row.handle) {
        if (!ensure_hidden()) return RowResult::uncertain;
        if (!row.backend->release(row.handle)) {
            row.uncertain = true;
            return RowResult::uncertain;
        }
    }
    if (failed) retired = row.root.generation;
    row = {};
    return failed ? RowResult::failed : RowResult::empty;
}
}

bool row_in_use() noexcept { return row.handle || row.uncertain; }

// Checked under the same service lock as show. This never creates a row.
bool permits_child(RowBackend& b, Root root) noexcept {
    return row.shown && !row.uncertain && row.backend==&b &&
           row.root.generation==root.generation && row.root.borrowed==root.borrowed &&
           b.permits(root,RowEvent::visible_tick);
}

// A suspended row retains its lease. Ask about the child operation directly
// without treating the row as visible or sending another suspend.
bool permits_child_switch(Root root) noexcept {
    return row.handle && !row.uncertain && row.backend &&
           row.root.generation==root.generation && row.root.borrowed==root.borrowed &&
           row.backend->permits(root,RowEvent::switch_child);
}

// Called only under the registry mutation guard.
RowResult update_row(RowBackend& b, Root root, RowEvent event, bool requested,
                     bool (*close_child)(Root) noexcept) noexcept {
    if (row.uncertain) return RowResult::uncertain;
    if (!root.borrowed || !root.generation || event==RowEvent::switch_child)
        return RowResult::refused;
    if (root.generation <= retired)
        return event==RowEvent::before_destroy ? RowResult::empty : RowResult::refused;
    if (row.backend && (row.backend!=&b || row.root.generation!=root.generation ||
                        row.root.borrowed!=root.borrowed)) return RowResult::refused;
    if (!b.permits(root,event)) return RowResult::refused;
    if (event==RowEvent::before_destroy) {
        // Never close a page for a refused, stale or unrelated event.
        if (!close_child(root)) {
            row.uncertain=true;
            return RowResult::uncertain;
        }
        retired=root.generation;
        return dispose(false);
    }
    if (!requested) return dispose(false);
    if (event==RowEvent::suspend) {
        if (!row.handle) return RowResult::empty;
        return ensure_hidden() ? RowResult::hidden : RowResult::uncertain;
    }
    if (event!=RowEvent::visible_tick) return RowResult::refused;
    if (row.shown) return RowResult::visible;
    if (!row.handle) {
        row.backend=&b;
        row.root=root;
        row.handle=b.create_hidden(root);
        if (!row.handle) return dispose(true);
        if (row.handle==root.borrowed) {
            row.uncertain=true; // Never hide or free a borrowed root.
            return RowResult::uncertain;
        }
    }
    // A scheduling limit, not an assertion about native loading times.
    constexpr unsigned max_attempts=60;
    auto state=b.prepare(row.handle,"Mods");
    if (state==Preparation::waiting && ++row.attempts<max_attempts)
        return RowResult::pending;
    if (state!=Preparation::ready) return dispose(true);
    row.attempts=0;
    row.shown=true; // A failed transition may already have made the row visible.
    if (!b.visibility(row.handle,true)) return dispose(true);
    return RowResult::visible;
}
}
