#include "pages.hpp"
#include <cstdio>
#include <cstdlib>
#include <string_view>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); std::abort(); } } while (false)

using namespace host;
using Event = RowEvent;
using Result = RowResult;
extern "C" N2Result n2_ready_v1();
extern "C" N2Result n2_shutdown_v1();
extern "C" N2Result n2_provider_query(uint32_t,uint32_t,const N2Api**);
constexpr Root root{2,42};

struct Row final : RowBackend {
    bool live=true, allowed=true, visible=false, fail_hide=false, fail_release=false;
    std::string trace;
    bool permits(Root r,Event) noexcept override {
        CHECK(live && r.generation==root.generation && r.borrowed==root.borrowed);
        return allowed;
    }
    Handle create_hidden(Root) noexcept override { return 74; }
    Preparation prepare(Handle,const char*) noexcept override { return Preparation::ready; }
    bool visibility(Handle,bool on) noexcept override {
        CHECK(live && visible!=on);
        visible=on;
        if (!on) trace+="hide ";
        return on || !fail_hide;
    }
    bool release(Handle) noexcept override {
        CHECK(live && !visible);
        trace+="release ";
        return !fail_release;
    }
};

struct Screen final : PageBackend {
    Row& row;
    const N2Api& api;
    Ticket key;
    Effect shown=Effect::committed, hidden=Effect::committed;
    bool independent=false;

    Screen(Row& r,const N2Api& a) : row(r),api(a) {}
    void check_reentry(const Ticket& t) {
        CHECK(activate(t,"go",0)==N2_BUSY);
        CHECK(back(*this,t)==N2_BUSY);
        CHECK(system_row(row,root,Event::before_destroy)==Result::refused);
        CHECK(api.detach(t.owner)==N2_BUSY);
        CHECK(n2_shutdown_v1()==N2_BUSY);
        CHECK(open_system_page(row,root,*this,{"sample","main",t.owner})==N2_BUSY);
    }
    Effect show(const PageView& view) noexcept override {
        key=view.key;
        check_reentry(key);
        return shown;
    }
    Effect hide(const Ticket& t) noexcept override {
        CHECK(t.visit==key.visit && (independent || row.live));
        row.trace+="page ";
        check_reentry(t);
        return hidden;
    }
};

int main(int argc,char** argv) {
    CHECK(argc==2);
    const std::string_view mode(argv[1]);
    const N2Api* api=nullptr;
    CHECK(n2_ready_v1()==N2_OK);
    CHECK(n2_provider_query(N2UI_VERSION,sizeof(N2Api),&api)==N2_OK);
    unsigned calls=0;
    N2Element button{"go","Go",N2_BUTTON,0,0,nullptr,
        [](void* p,uint32_t){ ++*static_cast<unsigned*>(p); },&calls};
    N2Page page{"main","Main",1,&button};
    N2Mod mod{"sample",1,&page};
    N2Owner owner{};
    CHECK(api->attach(&mod,&owner)==N2_OK);
    Row row;
    Screen ui(row,*api);
    const Ticket request{"sample","main",owner};
    const auto open=[&]{ return open_system_page(row,root,ui,request); };
    const auto destroy=[&]{ return system_row(row,root,Event::before_destroy); };
    CHECK(open()==N2_BUSY);
    CHECK(system_row(row,root,Event::visible_tick)==Result::visible);

    if (mode=="independent" || mode=="after-back" || mode=="no-page") {
        if (mode=="after-back") {
            CHECK(open()==N2_OK);
            const auto first=ui.key;
            CHECK(back(ui,first)==N2_OK && row.trace=="page ");
            CHECK(activate(first,"go",0)==N2_MISSING && !calls);
            row.trace.clear();
        }
        if (mode!="no-page") {
            ui.independent=true;
            CHECK(open_page(ui,request)==N2_OK);
        }
        CHECK(destroy()==Result::empty && row.trace=="hide release ");
        row.live=false;
        if (mode!="no-page") {
            CHECK(activate(ui.key,"go",0)==N2_OK && calls==1);
            CHECK(back(ui,ui.key)==N2_OK);
        }
        CHECK(api->detach(owner)==N2_OK && n2_shutdown_v1()==N2_OK);
        return 0;
    }

    Row other;
    if (mode=="wrong-root") {
        CHECK(open_system_page(other,root,ui,request)==N2_BUSY);
        CHECK(open_system_page(row,{3,42},ui,request)==N2_BUSY);
        CHECK(open_system_page(row,{2,99},ui,request)==N2_BUSY);
        row.allowed=false;
        CHECK(open()==N2_BUSY && !ui.key.visit);
        row.allowed=true;
    }
    if (mode=="unknown-show") ui.shown=Effect::unknown;
    if (mode=="unchanged-show") ui.shown=Effect::unchanged;
    CHECK(open()==(ui.shown==Effect::committed?N2_OK:N2_FAILURE));
    const Ticket old=ui.key;
    CHECK(old.visit);
    PageView current;
    if (mode=="wrong-root") {
        CHECK(system_row(other,root,Event::before_destroy)==Result::refused);
        CHECK(system_row(row,{3,42},Event::before_destroy)==Result::refused);
        CHECK(system_row(row,{2,99},Event::before_destroy)==Result::refused);
        row.allowed=false;
        CHECK(destroy()==Result::refused);
        row.allowed=true;
        CHECK(row.trace.empty() && current_page(old,current)==N2_OK);
    }

    if (mode=="unchanged-hide") ui.hidden=Effect::unchanged;
    if (mode=="unknown-hide" || mode=="unknown-back") ui.hidden=Effect::unknown;
    if (mode=="unknown-back") CHECK(back(ui,old)==N2_FAILURE);
    if (ui.hidden!=Effect::committed || ui.shown==Effect::unknown) {
        CHECK(destroy()==Result::uncertain);
        row.live=false;
        CHECK(destroy()==Result::uncertain);
        CHECK(activate(old,"go",0)==N2_BUSY && !calls);
        CHECK(back(ui,old)==N2_BUSY && current_page(old,current)==N2_BUSY);
        CHECK(dispatch(owner,"main","go",0)==N2_BUSY && !calls);
        CHECK(api->detach(owner)==N2_BUSY && n2_shutdown_v1()==N2_BUSY);
        CHECK(row.trace==(mode=="unknown-show"?"":"page "));
        return 0;
    }

    std::string_view expected="page hide release ";
    if (mode=="suspended") {
        CHECK(system_row(row,root,Event::suspend)==Result::hidden);
        CHECK(current_page(old,current)==N2_OK && row.trace=="hide ");
        expected="hide page release ";
    } else if (mode=="unchanged-show") {
        expected="hide release ";
    } else if (mode=="row-hide") {
        row.fail_hide=true;
        expected="page hide ";
    } else if (mode=="row-release") {
        row.fail_release=true;
    } else {
        CHECK(mode=="bound" || mode=="wrong-root");
    }
    const bool row_failure=row.fail_hide || row.fail_release;
    const auto result=row_failure?Result::uncertain:Result::empty;
    CHECK(destroy()==result);
    row.live=false;
    CHECK(destroy()==result && row.trace==expected);
    CHECK(current_page(old,current)==N2_MISSING && back(ui,old)==N2_MISSING);
    CHECK(activate(old,"go",0)==N2_MISSING && !calls);
    CHECK(api->detach(owner)==N2_OK);
    CHECK(n2_shutdown_v1()==(row_failure?N2_BUSY:N2_OK));
}
