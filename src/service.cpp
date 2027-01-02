#include "pages.hpp"
#include "menu_row.hpp"
namespace host {
bool row_in_use() noexcept;
bool permits_child(RowBackend&, Root) noexcept;
bool permits_child_switch(Root) noexcept;
RowResult update_row(RowBackend&, Root, RowEvent, bool, bool (*)(Root) noexcept) noexcept;
}
#include "service.hpp"
#include <type_traits>
#include <utility>

namespace {
struct Entry {
    host::Model model;
    bool quarantined=false;
    std::map<std::pair<std::string, std::string>, std::pair<N2Change, void *>> callbacks;
};
std::map<N2Owner, Entry> entries;
N2Owner next_owner = 1;
bool busy = false;
bool closed = false;
host::Ticket active;
host::Root parent{}; // zero generation for an independent visit
host::PageBackend* presenter=nullptr;
uint64_t next_visit=1;
bool uncertain=false;

void clear_visit() noexcept {
    active={};
    presenter=nullptr;
    parent={};
}

// update_row has validated the live row, backend and destruction phase.
// A failed teardown cannot safely be retried once the parent may be gone.
bool close_child(host::Root root) noexcept {
    if (!parent.generation) return true;
    if (uncertain || root.generation!=parent.generation || root.borrowed!=parent.borrowed ||
        !presenter || presenter->hide(active)!=host::Effect::committed) {
        uncertain=true;
        return false;
    }
    clear_visit();
    return true;
}

bool valid(const char *s, bool id = false) {
    if (!s || !*s) return false;
    for (unsigned i = 0; s[i]; ++i) {
        char c = s[i];
        if (i >= (id ? 64u : 256u)) return false;
        if (id && !(('a' <= c && c <= 'z') || ('0' <= c && c <= '9') ||
                    c == '.' || c == '-' || c == '_')) return false;
    }
    return true;
}

uint32_t range(uint32_t kind, uint32_t count) {
    switch (kind) {
        case N2_TOGGLE: return count ? 0 : 2;
        case N2_BUTTON: return count ? 0 : 1;
        case N2_CHOICE: return count >= 2 && count <= 64 ? count : 0;
        default: return 0;
    }
}

N2Result attach(const N2Mod *mod, N2Owner *out) noexcept try {
    if (closed || busy) return N2_BUSY;
    if (!out || *out || !mod || !valid(mod->id, true) ||
        !mod->pages || !mod->count || mod->count > 64) return N2_INVALID;
    for (const auto &item : entries)
        if (item.second.model.id == mod->id) return N2_DUPLICATE;

    Entry draft;
    draft.model.id = mod->id;
    for (uint32_t i = 0; i < mod->count; ++i) {
        const auto &p = mod->pages[i];
        if (!valid(p.id, true) || !valid(p.title) || !p.count ||
            p.count > 128 || !p.elements) return N2_INVALID;
        auto [it, fresh] = draft.model.pages.try_emplace(p.id);
        if (!fresh) return N2_DUPLICATE;
        auto &page = it->second;
        page.title = p.title;
        draft.model.page_order.emplace_back(p.id);
        for (uint32_t j = 0; j < p.count; ++j) {
            const auto &e = p.elements[j];
            if (!valid(e.id, true) || !valid(e.label) || !e.change ||
                e.initial >= range(e.kind, e.count) ||
                bool(e.choices) != bool(e.count)) return N2_INVALID;
            host::Control control{e.label, e.kind, e.initial, {}};
            for (uint32_t k = 0; k < e.count; ++k) {
                if (!valid(e.choices[k])) return N2_INVALID;
                control.choices.emplace_back(e.choices[k]);
            }
            if (!page.controls.emplace(e.id, std::move(control)).second) return N2_DUPLICATE;
            page.control_order.emplace_back(e.id);
            draft.callbacks[{p.id, e.id}] = {e.change, e.context};
        }
    }
    if (!next_owner) return N2_FAILURE;
    entries.emplace(next_owner, std::move(draft));
    *out = next_owner++;
    return N2_OK;
} catch (...) { return N2_FAILURE; }

N2Result detach(N2Owner owner) noexcept {
    if (closed || busy) return N2_BUSY;
    if (owner && active.owner==owner) return N2_BUSY;
    auto it=entries.find(owner);
    if (it==entries.end()) return N2_MISSING;
    // A callback may have changed external state before throwing. Its code
    // must remain loaded until process exit; ownership is no longer certain.
    if (it->second.quarantined) return N2_FAILURE;
    entries.erase(it);
    return N2_OK;
}
const N2Api api{N2UI_VERSION, sizeof(N2Api), attach, detach};
}

extern "C" N2Result n2_query(uint32_t version, uint32_t size, const N2Api **out) noexcept {
    if (!out) return N2_INVALID;
    *out = nullptr;
    if (version != api.version || size != api.size) return N2_VERSION;
    *out = &api;
    return N2_OK;
}

host::Model host::snapshot(N2Owner owner) {
    return entries.at(owner).model;
}

N2Result host::dispatch(N2Owner owner, const char *page, const char *id,
                        uint32_t value) noexcept try {
    if (closed || busy) return N2_BUSY;
    if (uncertain) return N2_BUSY;
    if (!valid(page, true) || !valid(id, true)) return N2_INVALID;
    auto it = entries.find(owner);
    if (it == entries.end()) return N2_MISSING;
    auto &entry = it->second;
    if (entry.quarantined) return N2_FAILURE;
    auto cb = entry.callbacks.find({page, id});
    if (cb == entry.callbacks.end()) return N2_MISSING;
    auto &control = entry.model.pages.at(page).controls.at(id);
    if (value >= range(control.kind, static_cast<uint32_t>(control.choices.size())))
        return N2_INVALID;
    struct Guard {
        Guard() { busy = true; }
        ~Guard() { busy = false; }
    } guard;
    try {
        cb->second.first(cb->second.second, value);
    } catch (...) {
        // Do not retry an action with unknown side effects or unload its code.
        entry.quarantined=true;
        return N2_FAILURE;
    }
    control.value = value;
    return N2_OK;
} catch (...) { return N2_FAILURE; }

bool host::close_if_idle() noexcept {
    if (busy || row_in_use() || !entries.empty()) return false;
    closed = true;
    return true;
}

host::RowResult host::system_row(RowBackend& backend, Root root, RowEvent event) noexcept {
    if (busy || closed) return RowResult::refused;
    busy=true;
    // Keep the row while a page is open so Back can restore focus. Otherwise
    // quarantined registrations must not keep an empty Mods row visible.
    bool requested=active.owner!=0;
    for (const auto& item : entries) requested=requested || !item.second.quarantined;
    const auto result=update_row(backend,root,event,requested,close_child);
    busy=false;
    return result;
}

namespace {
struct BusyScope {
    BusyScope() { busy=true; }
    ~BusyScope() { busy=false; }
};
bool matches(const host::Ticket& t) {
    return t.visit && t.visit==active.visit && t.owner==active.owner &&
           t.mod==active.mod && t.page==active.page;
}
}

namespace host {
static N2Result prepare_visit(Ticket& request, PageView& view) {
    if (request.visit || !next_visit) return N2_INVALID;
    auto e=entries.find(request.owner);
    if (e==entries.end() || e->second.model.id!=request.mod) return N2_MISSING;
    if (e->second.quarantined) return N2_FAILURE;
    const auto& pages=e->second.model.pages;
    auto it=pages.find(request.page);
    if (it==pages.end()) return N2_MISSING;
    request.visit=next_visit++;
    view={request,it->second};
    return N2_OK;
}

static N2Result open_visit(PageBackend& backend, Ticket request, RowBackend* row, Root root) noexcept try {
    if (closed || busy || active.owner) return N2_BUSY;
    PageView view;
    const auto result=prepare_visit(request,view);
    if (result!=N2_OK) return result;
    BusyScope lock;
    if (row && !permits_child(*row,root)) return N2_BUSY;
    auto effect=backend.show(view);
    if (effect==Effect::unchanged) return N2_FAILURE;
    active=std::move(request);
    presenter=&backend;
    parent=root;
    uncertain=effect!=Effect::committed;
    return uncertain ? N2_FAILURE : N2_OK;
} catch (...) { return N2_FAILURE; }

N2Result open_page(PageBackend& backend, Ticket request) noexcept {
    return open_visit(backend,std::move(request),nullptr,{});
}

N2Result open_system_page(RowBackend& row, Root root, PageBackend& backend, Ticket request) noexcept {
    return open_visit(backend,std::move(request),&row,root);
}

SwitchResult switch_page(PageBackend& backend, const Ticket& from, const Ticket& request) noexcept try {
    if (busy || closed) return SwitchResult::refused;
    if (uncertain) return SwitchResult::uncertain;
    if (presenter!=&backend || !matches(from) ||
        (request.owner==active.owner && request.page==active.page)) return SwitchResult::refused;
    const auto source=entries.find(active.owner);
    if (source==entries.end() || source->second.quarantined) return SwitchResult::refused;

    // Copy everything before hide, including a request that might alias UI state.
    Ticket next=request;
    PageView view;
    if (prepare_visit(next,view)!=N2_OK) return SwitchResult::refused;
    BusyScope lock;
    if (parent.generation && !permits_child_switch(parent)) return SwitchResult::refused;

    // Nothing after the first backend effect may throw and report "refused".
    static_assert(std::is_nothrow_move_assignable_v<Ticket>);
    const auto hidden=backend.hide(active);
    if (hidden==Effect::unchanged) return SwitchResult::unchanged;
    if (hidden!=Effect::committed) {
        uncertain=true; // Source may still be visible. Never try to show the target.
        return SwitchResult::uncertain;
    }
    const auto shown=backend.show(view);
    if (shown==Effect::unchanged) {
        clear_visit(); // Confirmed empty. Never resurrect an expired visit.
        return SwitchResult::closed;
    }
    active=std::move(next); // Retain the new owner even if show was ambiguous.
    uncertain=shown!=Effect::committed;
    return uncertain ? SwitchResult::uncertain : SwitchResult::switched;
} catch (...) { return SwitchResult::refused; }
} // namespace host

N2Result host::current_page(const Ticket& t, PageView& out) noexcept try {
    if (closed || busy || uncertain) return N2_BUSY;
    if (!matches(t)) return N2_MISSING;
    const auto& entry=entries.at(active.owner);
    if (entry.quarantined) return N2_FAILURE;
    out=PageView{active,entry.model.pages.at(active.page)};
    return N2_OK;
} catch (...) { return N2_FAILURE; }

N2Result host::activate(const Ticket& t, const std::string& id, uint32_t value) noexcept {
    if (closed || busy || uncertain) return N2_BUSY;
    if (!matches(t)) return N2_MISSING;
    if (id.find('\0')!=std::string::npos) return N2_INVALID;
    return dispatch(active.owner,active.page.c_str(),id.c_str(),value);
}

N2Result host::back(PageBackend& backend, const Ticket& t) noexcept {
    if (closed || busy || uncertain) return N2_BUSY;
    if (!matches(t) || presenter!=&backend) return N2_MISSING;
    BusyScope lock;
    auto effect=backend.hide(active);
    if (effect!=Effect::committed) {
        uncertain=effect!=Effect::unchanged;
        return N2_FAILURE;
    }
    clear_visit();
    return N2_OK;
}


N2Result host::catalogue(std::vector<Ticket>& out) noexcept try {
    if (busy || closed || uncertain) return N2_BUSY;
    std::map<std::string,N2Owner> sorted;
    for (const auto& item : entries)
        if (!item.second.quarantined) sorted.emplace(item.second.model.id,item.first);
    std::vector<Ticket> draft;
    for (const auto& item : sorted) {
        const auto& model=entries.at(item.second).model;
        for (const auto& page : model.page_order)
            draft.push_back({model.id,page,item.second,0});
    }
    out.swap(draft);
    return N2_OK;
} catch (...) { return N2_FAILURE; }
