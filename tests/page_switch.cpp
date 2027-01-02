#include "pages.hpp"
#include <cstdio>
#include <cstdlib>
#include <string_view>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); std::abort(); } } while (false)
using namespace host;
using S=SwitchResult;
using E=RowEvent;
using R=RowResult;
constexpr Root root{2,42};

struct Screen final : PageBackend, RowBackend {
    const N2Api* api{};
    Ticket last;
    Effect hiding=Effect::committed, showing=Effect::committed;
    bool visible=false, allow=true, fail_suspend=false;
    unsigned queries=0, releases=0;
    std::string trace;

    void check_busy(const Ticket& t) {
        CHECK(switch_page(*this,t,{})==S::refused);
        CHECK(activate(t,"go",0)==N2_BUSY && back(*this,t)==N2_BUSY);
        CHECK(system_row(*this,root,E::before_destroy)==R::refused);
        CHECK(api->detach(t.owner)==N2_BUSY && !close_if_idle());
    }
    bool permits(Root r,E event) noexcept override {
        CHECK(r.borrowed==root.borrowed && r.generation==root.generation);
        if (event!=E::switch_child) return true;
        ++queries;
        check_busy(last);
        return allow;
    }
    Handle create_hidden(Root) noexcept override { return 56; }
    Preparation prepare(Handle,const char*) noexcept override { return Preparation::ready; }
    bool visibility(Handle,bool on) noexcept override {
        CHECK(on!=visible);
        visible=on;
        trace+=on?"+":"-";
        return on || !fail_suspend;
    }
    bool release(Handle) noexcept override {
        CHECK(!visible && !releases);
        ++releases;
        trace+="R";
        return true;
    }
    Effect show(const PageView& view) noexcept override {
        last=view.key;
        trace+=last.page;
        check_busy(last);
        return showing;
    }
    Effect hide(const Ticket& key) noexcept override {
        CHECK(last.visit==key.visit);
        trace+="h";
        check_busy(key);
        return hiding;
    }
};

int main(int argc,char** argv) {
    CHECK(argc==2);
    const std::string_view mode(argv[1]);
    Screen ui, other;
    CHECK(n2_query(N2UI_VERSION,sizeof(N2Api),&ui.api)==N2_OK);
    other.api=ui.api;
    unsigned calls[2]{};
    const auto click=[](void* p,uint32_t){ ++*static_cast<unsigned*>(p); };
    N2Element buttons[]={{"go","First",N2_BUTTON,0,0,nullptr,click,&calls[0]},
                         {"go","Second",N2_BUTTON,0,0,nullptr,click,&calls[1]}};
    N2Page pages[]={{"a","A",1,&buttons[0]},{"b","B",1,&buttons[1]}};
    N2Mod mod{"sample",2,pages};
    N2Owner one{},two{};
    CHECK(ui.api->attach(&mod,&one)==N2_OK);
    // Same local ID as the source page, but a different owner and callback.
    N2Page other_page{"a","B",1,&buttons[1]};
    N2Mod second{"other",1,&other_page};
    CHECK(ui.api->attach(&second,&two)==N2_OK);
    const Ticket a{"sample","a",one}, b{"sample","b",one}, cross{"other","a",two};
    const auto destroy=[&]{return system_row(ui,root,E::before_destroy);};
    CHECK(system_row(ui,root,E::visible_tick)==R::visible);
    const bool independent=mode=="independent";
    CHECK((independent?open_page(ui,a):open_system_page(ui,root,ui,a))==N2_OK);
    const Ticket old=ui.last;
    CHECK(activate(old,"go",0)==N2_OK && calls[0]==1);
    if (mode=="failed-suspend") {
        ui.fail_suspend=true;
        CHECK(system_row(ui,root,E::suspend)==R::uncertain);
        CHECK(switch_page(ui,old,b)==S::refused && ui.trace=="+a-");
        CHECK(destroy()==R::uncertain && !close_if_idle());
        return 0;
    }
    if (mode!="visible") CHECK(system_row(ui,root,E::suspend)==R::hidden);
    CHECK(system_row(ui,root,E::switch_child)==R::refused && ui.queries==0);
    ui.trace.clear();

    if (mode=="refusals") {
        auto stale=old;
        ++stale.visit;
        CHECK(switch_page(other,old,b)==S::refused);
        CHECK(switch_page(ui,stale,b)==S::refused);
        CHECK(switch_page(ui,old,a)==S::refused);
        CHECK(switch_page(ui,old,{"sample","b",one,99})==S::refused);
        CHECK(switch_page(ui,old,{"other","b",one})==S::refused);
        CHECK(switch_page(ui,old,{"sample","missing",one})==S::refused);
        CHECK(ui.api->detach(two)==N2_OK);
        CHECK(switch_page(ui,old,cross)==S::refused && ui.queries==0);
        ui.allow=false;
        CHECK(switch_page(ui,old,b)==S::refused && ui.queries==1);
        CHECK(ui.trace.empty() && other.trace.empty());
        CHECK(activate(old,"go",0)==N2_OK && calls[0]==2);
        CHECK(destroy()==R::empty && ui.trace=="hR");
        CHECK(ui.api->detach(one)==N2_OK && close_if_idle());
        return 0;
    }

    if (mode=="hide-unchanged") ui.hiding=Effect::unchanged;
    if (mode=="hide-unknown") ui.hiding=Effect::unknown;
    if (mode=="show-unchanged") ui.showing=Effect::unchanged;
    if (mode=="show-unknown") ui.showing=Effect::unknown;
    const bool across=mode=="cross" || mode=="hide-unknown" || mode=="show-unknown";
    // The presenter overwrites this source ticket during a successful show.
    const auto result=switch_page(ui,ui.last,across?cross:b);
    const Ticket next=ui.last;
    CHECK(ui.queries==(independent?0u:1u));
    PageView view;
    if (mode=="hide-unknown" || mode=="show-unknown") {
        const bool source=mode=="hide-unknown";
        CHECK(result==S::uncertain);
        CHECK(ui.api->detach(source?one:two)==N2_BUSY);
        CHECK(ui.api->detach(source?two:one)==N2_OK);
        CHECK(activate(old,"go",0)==N2_BUSY && activate(next,"go",0)==N2_BUSY);
        CHECK(back(ui,next)==N2_BUSY && switch_page(ui,next,a)==S::uncertain);
        CHECK(destroy()==R::uncertain && destroy()==R::uncertain);
        CHECK(ui.trace==(source?"h":"ha") && !ui.releases && !close_if_idle());
        CHECK(calls[0]==1 && !calls[1]);
        return 0;
    }
    if (mode=="hide-unchanged") {
        CHECK(result==S::unchanged && ui.trace=="h");
        CHECK(activate(old,"go",0)==N2_OK && calls[0]==2 && !calls[1]);
        ui.hiding=Effect::committed;
        CHECK(destroy()==R::empty && ui.trace=="hhR");
    } else if (mode=="show-unchanged") {
        CHECK(result==S::closed && next.visit!=old.visit);
        CHECK(activate(old,"go",0)==N2_MISSING && activate(next,"go",0)==N2_MISSING);
        CHECK(destroy()==R::empty && ui.trace=="hbR");
        CHECK(calls[0]==1 && !calls[1]);
    } else {
        CHECK(result==S::switched && ui.trace==(across?"ha":"hb") && next.visit!=old.visit);
        CHECK(next.owner==(across?two:one));
        CHECK(current_page(next,view)==N2_OK && view.data.title=="B");
        CHECK(current_page(old,view)==N2_MISSING && back(ui,old)==N2_MISSING);
        CHECK(switch_page(ui,old,a)==S::refused && activate(old,"go",0)==N2_MISSING);
        CHECK(activate(next,"go",0)==N2_OK && calls[0]==1 && calls[1]==1);
        if (independent) {
            CHECK(destroy()==R::empty && ui.trace=="hbR");
            CHECK(activate(next,"go",0)==N2_OK && calls[1]==2);
            CHECK(back(ui,next)==N2_OK);
        } else if (mode=="round-trip") {
            CHECK(switch_page(ui,next,a)==S::switched && ui.last.visit!=old.visit);
            CHECK(activate(old,"go",0)==N2_MISSING && activate(ui.last,"go",0)==N2_OK);
            CHECK(destroy()==R::empty && ui.trace=="hbhahR");
            CHECK(activate(ui.last,"go",0)==N2_MISSING && calls[0]==2);
        } else {
            CHECK(mode=="suspended" || mode=="visible" || mode=="cross");
            CHECK(system_row(ui,{3,42},E::before_destroy)==R::refused);
            CHECK(ui.api->detach(next.owner)==N2_BUSY);
            CHECK(destroy()==R::empty);
            if (mode=="visible") CHECK(ui.trace=="hbh-R");
            else CHECK(ui.trace==(across?"hahR":"hbhR"));
        }
        CHECK(activate(next,"go",0)==N2_MISSING);
        CHECK(switch_page(ui,next,a)==S::refused);
    }
    CHECK(destroy()==R::empty && ui.releases==1);
    CHECK(ui.api->detach(one)==N2_OK && ui.api->detach(two)==N2_OK && close_if_idle());
}
