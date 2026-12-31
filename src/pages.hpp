#pragma once
#include "service.hpp"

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
N2Result current_page(const Ticket&, PageView&) noexcept;
N2Result activate(const Ticket&, const std::string& control, uint32_t value) noexcept;
N2Result back(PageBackend&, const Ticket&) noexcept;
}

