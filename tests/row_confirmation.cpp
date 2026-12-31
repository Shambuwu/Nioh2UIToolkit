#include "row_confirmation.hpp"
#include "service.hpp"
#include <cstdio>
#include <cstdlib>
#include <string_view>
#define CHECK(x) do {if (!(x)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#x);std::abort();}}while(false)
using namespace host;
using Focus=RowSelection::Focus;
constexpr Root root{17,41};
constexpr std::uintptr_t layout=51;
constexpr auto block=ConfirmDecision::block, stock=ConfirmDecision::stock, mods=ConfirmDecision::mods;
extern "C" N2Result hints_start(N2Query,N2Owner*,uint32_t*);

RowSelection selection(Focus focus=Focus::mods) {
    return {root,layout,3,23,focus,true};
}

void navigation() {
    RowConfirmation guard(root,layout,3,23);
    CHECK(guard.confirm(selection())==block);
    {
        auto entry=selection();
        const auto tick=guard.begin(entry);
        CHECK(guard.confirm(entry)==mods);
        // System may legitimately be inactive after the original confirm.
        entry={};
        CHECK(guard.confirm(entry)==block);
    }
    {
        const auto entry=selection(Focus::stock);
        const auto tick=guard.begin(entry);
        CHECK(guard.confirm(entry)==stock);
    }
    auto before=selection(Focus::stock);
    before.cursor=11; before.action=18;
    {
        // Stock already resolved a skip across disabled rows.
        const auto tick=guard.begin(before);
        CHECK(guard.confirm(before)==stock);
    }
    auto wrapped=before;
    wrapped.cursor=0;wrapped.action=1;
    {
        const auto tick=guard.begin(before);
        CHECK(guard.confirm(wrapped)==block);
        CHECK(guard.confirm(wrapped)==block);
    }
    {
        const auto tick=guard.begin(wrapped);
        CHECK(guard.confirm(wrapped)==stock);
    }
    {
        // The pointer path can supply Mods focus after reconciling hover.
        const auto tick=guard.begin(selection());
        CHECK(guard.confirm(selection())==mods);
    }
    {
        const auto tick=guard.begin(selection());
        CHECK(guard.confirm(selection(Focus::stock))==block);
        CHECK(guard.confirm(selection())==block);
    }
    {
        auto disabled=selection(Focus::stock);
        disabled.enabled=false;
        const auto tick=guard.begin(disabled);
        CHECK(guard.confirm(disabled)==block);
    }
    {
        const auto tick=guard.begin(selection());
        auto action_only=selection();
        ++action_only.action;
        CHECK(guard.confirm(action_only)==block);
    }
}

void safety() {
    RowConfirmation guard(root,layout,3,23);
    for (unsigned i=0;i<4;++i) {
        const auto tick=guard.begin(selection());
        auto changed=selection();
        if (i==0) ++changed.root.borrowed;
        if (i==1) ++changed.root.generation;
        if (i==2) ++changed.layout;
        if (i==3) changed.focus=Focus::unknown;
        CHECK(guard.confirm(changed)==block);
    }
    {
        const auto outer=guard.begin(selection());
        {
            const auto inner=guard.begin(selection());
            CHECK(guard.confirm(selection())==block);
        }
        CHECK(guard.confirm(selection())==block);
    }
    {
        const auto tick=guard.begin(selection());
        std::thread foreign([&]{
            const auto wrong=guard.begin(selection());
            CHECK(guard.confirm(selection())==block);
            CHECK(!guard.retire(root,layout,true));
        });
        foreign.join();
        CHECK(guard.confirm(selection())==mods);
        CHECK(guard.confirm(selection(Focus::stock))==block);
    }
    {
        auto invalid=selection();
        ++invalid.cursor;
        const auto tick=guard.begin(invalid);
        CHECK(guard.confirm(invalid)==block);
    }
    {
        const auto tick=guard.begin(selection());
        CHECK(!guard.retire(root,layout,true));
        CHECK(guard.confirm(selection())==block);
    }
}

struct Fake final : RowBackend {
    bool hide_fails=false, release_fails=false, shown=false;
    unsigned releases=0;
    bool permits(Root,RowEvent) noexcept override {return true;}
    Handle create_hidden(Root) noexcept override {return 110;}
    Preparation prepare(Handle h,const char* label) noexcept override {
        CHECK(h==110 && !shown && std::string_view(label)=="Mods");
        return Preparation::ready;
    }
    bool visibility(Handle h,bool on) noexcept override {
        CHECK(h==110);
        if (!on && hide_fails) return false;
        shown=on;
        return true;
    }
    bool release(Handle h) noexcept override {
        CHECK(h==110 && !shown); ++releases;
        return !release_fails;
    }
};

void lifecycle(std::string_view which) {
    Fake backend;
    backend.hide_fails=which=="hide";
    backend.release_fails=which=="release";
    const N2Api* api=nullptr;
    CHECK(n2_query(N2UI_VERSION,sizeof(N2Api),&api)==N2_OK);
    N2Owner owner{};
    uint32_t enabled=0;
    CHECK(hints_start(n2_query,&owner,&enabled)==N2_OK);
    CHECK(system_row(backend,root,RowEvent::visible_tick)==RowResult::visible && backend.shown);
    RowConfirmation guard(root,layout,3,23);
    {
        const auto tick=guard.begin(selection());
        CHECK(guard.confirm(selection())==mods);
        CHECK(guard.confirm(selection(Focus::stock))==block);
    }
    const auto result=system_row(backend,root,RowEvent::before_destroy);
    CHECK(guard.retire(root,layout,result==RowResult::empty)==(which=="cleanup"));
    if (which=="cleanup") CHECK(result==RowResult::empty && !backend.shown && backend.releases==1);
    if (which=="hide") CHECK(result==RowResult::uncertain && backend.shown && !backend.releases);
    if (which=="release") CHECK(result==RowResult::uncertain && !backend.shown && backend.releases==1);
    CHECK(!guard.retire(root,layout,true));
    const auto tick=guard.begin(selection(Focus::stock));
    CHECK(guard.confirm(selection(Focus::stock))==block);
    CHECK(api->detach(owner)==N2_OK);
}

int main(int argc,char** argv) {
    CHECK(argc==2);
    const std::string_view which=argv[1];
    if (which=="navigation") navigation();
    else if (which=="safety") safety();
    else if (which=="cleanup" || which=="hide" || which=="release") lifecycle(which);
    else CHECK(false);
}
