#include "pages.hpp"
#include <cstdio>
#include <cstdlib>
using namespace host;
extern "C" N2Result hints_start(N2Query,N2Owner*,uint32_t*);
extern "C" N2Result palette_start(N2Query,N2Owner*,uint32_t*);
#define CHECK(x) do { if (!(x)) {std::fprintf(stderr,"%d %s\n",__LINE__,#x);std::abort();} } while(false)
const N2Api* api;
struct Screen final : PageBackend {
    PageView view;
    Effect result=Effect::committed;
    bool shown=false;
    Effect show(const PageView& v) noexcept override {
        CHECK(api->detach(v.key.owner)==N2_BUSY);
        CHECK(activate(v.key,"mode",1)==N2_BUSY);
        view=v;
        shown=result!=Effect::unchanged;
        return result;
    }
    Effect hide(const Ticket& t) noexcept override {
        CHECK(shown && t.visit==view.key.visit);
        CHECK(back(*this,t)==N2_BUSY);
        if(result!=Effect::unchanged) shown=false;
        return result;
    }
};
struct Probe {
    Screen* ui;
    int calls=0;
    static void change(void* ctx,uint32_t) {
        auto& p=*static_cast<Probe*>(ctx);
        ++p.calls;
        auto& ui=*p.ui;
        const auto key=ui.view.key;
        PageView v;
        CHECK(activate(key,"mode",0)==N2_BUSY);
        CHECK(back(ui,key)==N2_BUSY);
        CHECK(current_page(key,v)==N2_BUSY);
        CHECK(open_page(ui,key)==N2_BUSY);
        CHECK(api->detach(key.owner)==N2_BUSY);
        CHECK(!close_if_idle());
    }
};

int main(int argc,char** argv) {
    CHECK(argc==2 && n2_query(N2UI_VERSION,sizeof(N2Api),&api)==N2_OK);
    const std::string path=argv[1];
    N2Owner a{},b{};
    uint32_t enabled=0,color[2]{};
    auto hints=[&]{CHECK(hints_start(n2_query,&a,&enabled)==N2_OK);};
    auto palette=[&]{CHECK(palette_start(n2_query,&b,color)==N2_OK);};
    if(path=="reverse"){palette();hints();}else{hints();palette();}
    Screen ui,other;
    PageView now;
    std::vector<Ticket> list;
    CHECK(catalogue(list)==N2_OK && list.size()==2);
    auto h=list.front(),p=list.back();
    CHECK(h.mod=="demo.hints" && h.page=="main" && h.owner==a);
    CHECK(p.mod=="demo.palette" && p.page=="main" && p.owner==b);
    CHECK(open_page(ui,{"demo.palette","main",a})==N2_MISSING);
    CHECK(open_page(ui,{"demo.hints","missing",a})==N2_MISSING);
    if(path=="unknown_show" || path=="unknown_hide"){
        if(path=="unknown_show"){
            ui.result=Effect::unknown;
            CHECK(open_page(ui,h)==N2_FAILURE);
        } else {
            CHECK(open_page(ui,h)==N2_OK);
            ui.result=Effect::unknown;
            CHECK(back(ui,ui.view.key)==N2_FAILURE);
        }
        CHECK(back(ui,ui.view.key)==N2_BUSY);
        CHECK(activate(ui.view.key,"mode",1)==N2_BUSY && !enabled);
        CHECK(dispatch(a,"main","mode",1)==N2_BUSY);
        CHECK(api->detach(a)==N2_BUSY && !close_if_idle());
        CHECK(open_page(ui,p)==N2_BUSY);
        CHECK(api->detach(b)==N2_OK);
        return 0;
    }
    ui.result=Effect::unchanged;
    CHECK(open_page(ui,h)==N2_FAILURE && !ui.shown);
    auto failed=ui.view.key;
    ui.result=Effect::committed;
    CHECK(open_page(ui,h)==N2_OK);
    auto first=ui.view.key;
    CHECK(activate(failed,"mode",1)==N2_MISSING);
    CHECK(ui.view.data.title=="Hints" && ui.view.data.control_order.size()==1);
    auto toggle=ui.view.data.controls.at("mode");
    CHECK(toggle.kind==N2_TOGGLE && toggle.label=="Show hints" && toggle.value==0);
    CHECK(open_page(ui,p)==N2_BUSY && api->detach(a)==N2_BUSY);
    CHECK(back(other,first)==N2_MISSING);
    CHECK(activate(first,"apply",0)==N2_MISSING);
    CHECK(activate(first,std::string("mode\0other",10),1)==N2_INVALID);
    CHECK(activate(first,"mode",2)==N2_INVALID && enabled==0);
    CHECK(activate(first,"mode",1)==N2_OK && enabled==1 && color[0]==0);
    CHECK(current_page(first,now)==N2_OK && now.data.controls.at("mode").value==1);
    ui.result=Effect::unchanged;
    CHECK(back(ui,first)==N2_FAILURE && ui.shown && api->detach(a)==N2_BUSY);
    ui.result=Effect::committed;
    CHECK(back(ui,first)==N2_OK && !ui.shown);
    CHECK(open_page(ui,h)==N2_OK && ui.view.key.visit!=first.visit);
    CHECK(activate(first,"mode",0)==N2_MISSING && enabled==1);
    CHECK(back(ui,ui.view.key)==N2_OK);
    CHECK(open_page(ui,p)==N2_OK);
    auto second=ui.view.key;
    const auto& data=ui.view.data;
    CHECK(data.title=="Palette" && data.control_order==std::vector<std::string>({"mode","apply"}));
    const auto& mode=data.controls.at("mode");
    CHECK(mode.label=="Accent" && mode.kind==N2_CHOICE && mode.value==0);
    CHECK(mode.choices==std::vector<std::string>({"Blue","Gold"}));
    CHECK(data.controls.at("apply").kind==N2_BUTTON && data.controls.at("apply").label=="Apply");
    CHECK(api->detach(a)==N2_OK);
    CHECK(activate(first,"mode",0)==N2_MISSING);
    CHECK(activate(second,"mode",1)==N2_OK && color[0]==1 && !color[1]);
    CHECK(activate(second,"apply",0)==N2_OK && color[1]==1);
    CHECK(back(ui,second)==N2_OK && api->detach(b)==N2_OK);
    CHECK(current_page(second,now)==N2_MISSING);
    a=0; hints();
    CHECK(h.owner!=a && open_page(ui,h)==N2_MISSING);
    CHECK(catalogue(list)==N2_OK && list.size()==1);
    CHECK(list.front().mod==h.mod && list.front().page==h.page && list.front().owner==a);
    h=list.front();
    CHECK(open_page(ui,h)==N2_OK && activate(first,"mode",0)==N2_MISSING);
    CHECK(back(ui,ui.view.key)==N2_OK && api->detach(a)==N2_OK);
    CHECK(catalogue(list)==N2_OK && list.empty());
    Probe probe{&ui};
    N2Element elem{"mode","Nested",N2_TOGGLE,0,0,nullptr,Probe::change,&probe};
    N2Page page{"main","Probe",1,&elem};
    N2Mod mod{"test.nested",1,&page};
    N2Owner c{};
    CHECK(api->attach(&mod,&c)==N2_OK);
    CHECK(open_page(ui,{"test.nested","main",c})==N2_OK);
    CHECK(activate(ui.view.key,"mode",1)==N2_OK && probe.calls==1);
    CHECK(back(ui,ui.view.key)==N2_OK && api->detach(c)==N2_OK && close_if_idle());
}

