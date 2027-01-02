#pragma once
#include "service.hpp"
#include "menu_row.hpp"

namespace host {
// Stable address within a mod. Owner and visit invalidate queued input.
struct Ticket {
    std::string mod, page;
    N2Owner owner{};
    uint64_t visit{};
};
struct PageView {
    Ticket key;
    Page data; // owned descriptor snapshot, no function or context pointers
};
enum class Effect { committed, unchanged, unknown };
struct PageBackend {
    virtual Effect show(const PageView&) noexcept = 0;
    virtual Effect hide(const Ticket&) noexcept = 0;
    virtual ~PageBackend() = default;
};
// Single host thread. Backend must outlive its active visit.
N2Result catalogue(std::vector<Ticket>& out) noexcept;
N2Result open_page(PageBackend&, Ticket request) noexcept;
// Opt in only for a child of the currently visible System row. On accepted
// before_destroy the service hides this visit before touching the row. The
// presenter must support hide without reactivating a parent being destroyed.
// Keep both backends alive on uncertainty. Ordinary open_page stays independent.
N2Result open_system_page(RowBackend&, Root, PageBackend&, Ticket request) noexcept;
// Switching retains the presenter and parent. The presenter copies the new
// ticket during show(). A committed hide permanently expires the old ticket.
enum class SwitchResult { refused, unchanged, switched, closed, uncertain };
[[nodiscard]] SwitchResult switch_page(PageBackend&, const Ticket& from,
                                       const Ticket& request) noexcept;
N2Result current_page(const Ticket&, PageView&) noexcept;
N2Result activate(const Ticket&, const std::string& control, uint32_t value) noexcept;
N2Result back(PageBackend&, const Ticket&) noexcept;
}

