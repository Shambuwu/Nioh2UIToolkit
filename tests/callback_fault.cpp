#include "menu_row.hpp"
#include "pages.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

namespace {
struct State { unsigned calls = 0; };
void fail_after_effect(void* context, uint32_t) {
    ++static_cast<State*>(context)->calls;
    throw 7;
}
void succeed(void* context, uint32_t) {
    ++static_cast<State*>(context)->calls;
}
class Screen final : public host::PageBackend {
public:
    host::Ticket key;
    host::Effect show(const host::PageView& view) noexcept override {
        key=view.key;
        return host::Effect::committed;
    }
    host::Effect hide(const host::Ticket& ticket) noexcept override {
        CHECK(ticket.visit==key.visit);
        key={};
        return host::Effect::committed;
    }
};
class Row final : public host::RowBackend {
public:
    unsigned released=0;
    bool permits(host::Root, host::RowEvent) noexcept override { return true; }
    Handle create_hidden(host::Root) noexcept override { return 3; }
    host::Preparation prepare(Handle, const char*) noexcept override { return host::Preparation::ready; }
    bool visibility(Handle, bool) noexcept override { return true; }
    bool release(Handle) noexcept override { ++released; return true; }
};
}

int main() {
    const N2Api* api=nullptr;
    CHECK(n2_query(N2UI_VERSION, sizeof(N2Api), &api)==N2_OK);
    State bad, good;
    const N2Element bad_control{"enabled","Enabled",N2_TOGGLE,0,0,nullptr,fail_after_effect,&bad};
    const N2Element good_control{"enabled","Enabled",N2_TOGGLE,0,0,nullptr,succeed,&good};
    const N2Page bad_page{"main","Bad",1,&bad_control}, good_page{"main","Good",1,&good_control};
    const N2Mod bad_mod{"bad",1,&bad_page}, good_mod{"good",1,&good_page};
    N2Owner a=0, b=0;
    CHECK(api->attach(&bad_mod,&a)==N2_OK);
    CHECK(api->attach(&good_mod,&b)==N2_OK);
    std::vector<host::Ticket> pages;
    CHECK(host::catalogue(pages)==N2_OK && pages.size()==2);
    const auto bad_ticket=pages[0];
    CHECK(bad_ticket.owner==a);
    Row row;
    constexpr host::Root root{1,2};
    CHECK(host::system_row(row,root,host::RowEvent::visible_tick)==host::RowResult::visible);
    Screen screen;
    CHECK(host::open_page(screen,bad_ticket)==N2_OK);
    const auto visit=screen.key;
    CHECK(host::activate(visit,"enabled",1)==N2_FAILURE && bad.calls==1);
    CHECK(host::activate(visit,"enabled",1)==N2_FAILURE && bad.calls==1);
    CHECK(host::dispatch(a,"main","enabled",1)==N2_FAILURE && bad.calls==1);
    CHECK(host::snapshot(a).pages.at("main").controls.at("enabled").value==0);
    host::PageView view;
    CHECK(host::current_page(visit,view)==N2_FAILURE);
    CHECK(api->detach(a)==N2_BUSY); // The active page must be closed first.
    CHECK(host::dispatch(b,"main","enabled",1)==N2_OK && good.calls==1);
    CHECK(api->detach(b)==N2_OK);
    CHECK(host::catalogue(pages)==N2_OK && pages.empty());
    CHECK(host::system_row(row,root,host::RowEvent::visible_tick)==host::RowResult::visible);
    CHECK(host::back(screen,visit)==N2_OK);
    CHECK(host::open_page(screen,bad_ticket)==N2_FAILURE);
    CHECK(host::system_row(row,root,host::RowEvent::visible_tick)==host::RowResult::empty);
    CHECK(row.released==1);
    CHECK(api->detach(a)==N2_FAILURE);
    CHECK(!host::close_if_idle());
}
