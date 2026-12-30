#include "menu_row.hpp"
#include "n2ui.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

extern "C" N2Result n2_ready_v1();
extern "C" N2Result n2_provider_query(uint32_t,uint32_t,const N2Api**);
extern "C" N2Result n2_shutdown_v1();
extern "C" N2Result hints_start(N2Query, N2Owner*, uint32_t*);
extern "C" N2Result palette_start(N2Query, N2Owner*, uint32_t*);

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#expr); std::exit(1); } } while (0)
using namespace host;
using R=RowResult;
using E=RowEvent;

struct Fake : RowBackend {
    std::thread::id thread=std::this_thread::get_id();
    Root root{1,100};
    unsigned creates=0, frees=0, shows=0, hides=0, prepares=0;
    bool allocated=false, shown=false, allowed=true, fail_show=false, fail_hide=false, fail_before=false;
    bool alias=false, fail_release=false, fail_create=false;
    Preparation next=Preparation::ready;
    R send(E e) { return system_row(*this,root,e); }
    bool permits(Root r,E) noexcept override {
        return allowed && std::this_thread::get_id()==thread &&
               root.borrowed==r.borrowed && root.generation==r.generation;
    }
    Handle create_hidden(Root r) noexcept override {
        CHECK(!allocated && !shown);
        CHECK(send(E::visible_tick)==R::refused);
        CHECK(n2_shutdown_v1()==N2_BUSY);
        if (alias) return r.borrowed;
        if (fail_create) return 0;
        allocated=true;
        return 1000+(++creates);
    }
    Preparation prepare(Handle h,const char* label) noexcept override {
        CHECK(allocated && h==1000+creates && !shown && !std::strcmp(label,"Mods"));
        ++prepares;
        return next;
    }
    bool visibility(Handle h,bool on) noexcept override {
        CHECK(allocated && h==1000+creates && shown!=on);
        on ? ++shows : ++hides;
        if (!on && fail_hide && fail_before) return false;
        shown=on;
        return !(on ? fail_show : fail_hide);
    }
    bool release(Handle h) noexcept override {
        CHECK(allocated && h==1000+creates && !shown);
        CHECK(send(E::before_destroy)==R::refused);
        CHECK(n2_shutdown_v1()==N2_BUSY);
        ++frees;
        allocated=false;
        return !fail_release;
    }
};

int main(int argc,char** argv) {
    CHECK(argc==2 || argc==3);
    Fake b;
    const N2Api* api=nullptr;
    N2Owner one=0,two=0;
    uint32_t hints=0, palette[2]{};
    CHECK(n2_ready_v1()==N2_OK);
    CHECK(n2_provider_query(1,sizeof(N2Api),&api)==N2_OK);
    CHECK(b.send(E::visible_tick)==R::empty);
    CHECK(hints_start(n2_provider_query,&one,&hints)==N2_OK);
    CHECK(palette_start(n2_provider_query,&two,palette)==N2_OK);
    if (argc==3) {
        b.fail_hide=true;
        b.fail_before=!std::strcmp(argv[2],"before");
        CHECK(b.fail_before || !std::strcmp(argv[2],"after"));
        b.fail_show=!std::strcmp(argv[1],"rollback");
        if (b.fail_show) {
            CHECK(b.send(E::visible_tick)==R::uncertain);
        } else {
            CHECK(b.send(E::visible_tick)==R::visible);
            if (!std::strcmp(argv[1],"detach")) {
                CHECK(api->detach(one)==N2_OK && api->detach(two)==N2_OK);
                one=0;
                CHECK(b.send(E::visible_tick)==R::uncertain);
            } else {
                CHECK(b.send(!std::strcmp(argv[1],"suspend") ?
                             E::suspend : E::before_destroy)==R::uncertain);
            }
        }
        if (one) CHECK(api->detach(one)==N2_OK && api->detach(two)==N2_OK);
        CHECK(b.send(E::before_destroy)==R::uncertain);
        ++b.root.generation;
        CHECK(b.send(E::visible_tick)==R::uncertain);
        CHECK(b.shown==b.fail_before && b.allocated && !b.frees);
        CHECK(b.creates==1 && b.shows==1 && b.hides==1 && b.prepares==1);
        CHECK(n2_shutdown_v1()==N2_BUSY);
        return 0;
    }
    if (std::strcmp(argv[1],"normal")) {
        b.alias=!std::strcmp(argv[1],"alias");
        b.fail_release=!std::strcmp(argv[1],"release_failure");
        CHECK(b.alias || b.fail_release);
        if (b.alias) CHECK(b.send(E::visible_tick)==R::uncertain);
        else CHECK(b.send(E::visible_tick)==R::visible);
        CHECK(b.send(E::before_destroy)==R::uncertain);
        CHECK(b.send(E::before_destroy)==R::uncertain);
        CHECK(api->detach(one)==N2_OK && api->detach(two)==N2_OK);
        CHECK(b.frees==(b.alias?0u:1u) && n2_shutdown_v1()==N2_BUSY);
        return 0;
    }
    b.allowed=false;
    CHECK(b.send(E::visible_tick)==R::refused);
    b.allowed=true;
    std::thread wrong([&] { CHECK(b.send(E::visible_tick)==R::refused); });
    wrong.join();
    CHECK(b.creates==0);
    b.next=Preparation::waiting;
    CHECK(b.send(E::visible_tick)==R::pending && !b.shown);
    CHECK(b.send(E::suspend)==R::hidden);
    b.next=Preparation::ready;
    CHECK(b.send(E::visible_tick)==R::visible);
    CHECK(b.send(E::visible_tick)==R::visible && b.shows==1 && b.prepares==2);
    CHECK(b.send(E::suspend)==R::hidden && b.send(E::suspend)==R::hidden);
    CHECK(b.send(E::visible_tick)==R::visible && b.creates==1 && b.shows==2);
    CHECK(api->detach(one)==N2_OK && b.send(E::visible_tick)==R::visible);
    const Root old=b.root;
    ++b.root.generation;
    CHECK(b.send(E::visible_tick)==R::refused && b.frees==0);
    b.root=old;
    CHECK(b.send(E::before_destroy)==R::empty && b.frees==1 && b.hides==2);
    CHECK(b.send(E::before_destroy)==R::empty && b.frees==1);
    CHECK(b.send(E::visible_tick)==R::refused);
    ++b.root.generation;
    b.next=Preparation::waiting;
    CHECK(b.send(E::visible_tick)==R::pending);
    CHECK(system_row(b,old,E::before_destroy)==R::empty && b.allocated);
    CHECK(b.send(E::before_destroy)==R::empty && !b.allocated);
    ++b.root.generation;
    for (int i=0;i<59;++i) CHECK(b.send(E::visible_tick)==R::pending);
    CHECK(b.send(E::visible_tick)==R::failed && !b.allocated);
    CHECK(b.send(E::visible_tick)==R::refused);
    ++b.root.generation;
    b.next=Preparation::failed;
    CHECK(b.send(E::visible_tick)==R::failed && !b.allocated);
    ++b.root.generation;
    b.next=Preparation::ready;
    b.fail_create=true;
    CHECK(b.send(E::visible_tick)==R::failed && !b.allocated);
    b.fail_create=false;
    ++b.root.generation;
    b.fail_show=true;
    CHECK(b.send(E::visible_tick)==R::failed && !b.allocated);
    b.fail_show=false;
    ++b.root.generation;
    for (int i=0;i<50;++i) {
        ++b.root.generation;
        CHECK(b.send(E::visible_tick)==R::visible);
        CHECK(b.send(E::before_destroy)==R::empty);
    }
    ++b.root.generation;
    CHECK(b.send(E::visible_tick)==R::visible);
    CHECK(api->detach(two)==N2_OK && n2_shutdown_v1()==N2_BUSY);
    CHECK(b.send(E::visible_tick)==R::empty && !b.allocated);
    CHECK(b.creates==b.frees && b.shows==b.hides);
    CHECK(n2_shutdown_v1()==N2_OK);
    CHECK(b.send(E::visible_tick)==R::refused);
    std::printf("created %u released %u shown %u hidden %u\n",b.creates,b.frees,b.shows,b.hides);
}
