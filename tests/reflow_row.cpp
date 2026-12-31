#include "reflow_row.hpp"
#include "service.hpp"
#include <cstdio>
#include <cstdlib>
#include <string_view>

#define CHECK(e) do {if (!(e)) {std::fprintf(stderr,"failed %d: %s\n",__LINE__,#e);std::abort();}}while(false)
using namespace host;
using namespace std::literals;
constexpr Root root{1,10};
constexpr ReflowRoot context{root,20};
constexpr ReflowPosition original{0,1},target{0,4};
constexpr ReflowTarget plan[]={{30,target}};
extern "C" N2Result hints_start(N2Query,N2Owner*,uint32_t*);

struct Backend final : RowBackend, ReflowBackend {
    std::string_view mode;
    bool shown=false, lease=false, stale=false;
    unsigned writes=0, hides=0, shows=0, releases=0;
    ReflowPosition value=original;
    ReflowRow* adapter=nullptr;

    explicit Backend(std::string_view s) : mode(s) {}
    bool current(ReflowRoot r) noexcept override {
        return !stale && r.layout==20 && r.root.generation==1 && r.root.borrowed==10;
    }
    bool read(ReflowRoot r,std::uintptr_t node,ReflowPosition& out) noexcept override {
        if (!current(r) || node!=30) return false;
        out=value;
        return true;
    }
    bool write_if(ReflowRoot r,std::uintptr_t node,ReflowPosition expected,ReflowPosition dest) noexcept override {
        CHECK(current(r) && node==30 && value==expected && !shown);
        CHECK(system_row(*adapter,root,RowEvent::suspend)==RowResult::refused);
        CHECK(!adapter->visibility(40,false));
        ++writes;
        const bool rolling=dest==original;
        if ((!rolling && mode=="apply-before") || (rolling && mode=="restore-before")) return false;
        value=dest;
        if ((!rolling && mode=="apply-after") || (rolling && mode=="restore-after")) return false;
        return true;
    }
    bool permits(Root,RowEvent) noexcept override {return mode!="refused";}
    Handle create_hidden(Root) noexcept override {
        CHECK(!lease && value==original);
        lease=true;
        return mode=="alias"?20:40;
    }
    Preparation prepare(Handle h,const char*) noexcept override {
        CHECK(h==40 && !shown && value==original);
        return mode=="pending"?Preparation::waiting:Preparation::ready;
    }
    bool visibility(Handle h,bool show) noexcept override {
        CHECK(h==40 && lease && value==target);
        if (show) {
            ++shows;
            if (mode=="show-before") return false;
            shown=true;
            return mode!="show-after";
        }
        ++hides;
        if (mode=="hide-before") return false;
        shown=false;
        return mode!="hide-after";
    }
    bool release(Handle h) noexcept override {
        CHECK(h==40 && lease && !shown && value==original);
        ++releases;
        if (mode=="release-failure") return false;
        lease=false;
        return true;
    }
};

int main(int argc,char** argv) {
    CHECK(argc==2);
    const std::string_view mode=argv[1];
    Backend backend(mode);
    ReflowRow row(backend,backend,context,plan,1);
    backend.adapter=&row;
    const N2Api* api=nullptr;
    N2Owner owner{};
    uint32_t state=0;
    CHECK(n2_query(N2UI_VERSION,sizeof(N2Api),&api)==N2_OK);
    CHECK(hints_start(n2_query,&owner,&state)==N2_OK);
    CHECK(system_row(row,{2,10},RowEvent::visible_tick)==RowResult::refused);
    std::thread foreign([&]{CHECK(system_row(row,root,RowEvent::visible_tick)==RowResult::refused);});
    foreign.join();
    CHECK(!backend.writes && !backend.lease);
    const auto tick=system_row(row,root,RowEvent::visible_tick);
    if (mode=="refused") {
        CHECK(tick==RowResult::refused && !backend.writes && !backend.lease);
    } else if (mode=="alias") {
        CHECK(tick==RowResult::uncertain && !backend.writes && !backend.releases);
    } else if (mode=="pending") {
        CHECK(tick==RowResult::pending && !backend.writes);
        CHECK(system_row(row,root,RowEvent::before_destroy)==RowResult::empty);
        CHECK(backend.releases==1 && !backend.writes);
    } else if (mode=="apply-before" || mode=="apply-after" || mode=="show-before" || mode=="show-after") {
        CHECK(tick==RowResult::failed && !backend.shown && backend.value==original && backend.releases==1);
        CHECK(backend.hides==(mode.substr(0,4)=="show"?1u:0u));
        CHECK(backend.writes==(mode=="apply-before"?1u:2u));
    } else {
        CHECK(tick==RowResult::visible && backend.shown && backend.writes==1);
        CHECK(system_row(row,root,RowEvent::visible_tick)==RowResult::visible && backend.writes==1);
        if (mode=="stale") backend.stale=true;
        const auto event=mode=="release-failure"?RowEvent::before_destroy:RowEvent::suspend;
        const auto result=system_row(row,root,event);
        if (mode=="normal" || mode=="restore-after") {
            CHECK(result==RowResult::hidden && backend.value==original && backend.writes==2);
            CHECK(system_row(row,root,RowEvent::suspend)==RowResult::hidden && backend.writes==2);
            CHECK(system_row(row,root,RowEvent::visible_tick)==RowResult::visible && backend.writes==3);
            CHECK(system_row(row,root,RowEvent::before_destroy)==RowResult::empty);
            CHECK(backend.writes==4 && backend.releases==1 && backend.value==original);
        } else if (mode=="stale") {
            CHECK(result==RowResult::refused && backend.writes==1 && !backend.hides && !backend.releases);
        } else {
            CHECK(result==RowResult::uncertain);
            CHECK(backend.releases==(mode=="release-failure"?1u:0u));
            CHECK(backend.writes==(mode=="hide-before" || mode=="hide-after"?1u:2u));
            const auto writes=backend.writes,hides=backend.hides,releases=backend.releases;
            CHECK(system_row(row,root,RowEvent::before_destroy)==RowResult::uncertain);
            CHECK(backend.writes==writes && backend.hides==hides && backend.releases==releases);
        }
    }
    CHECK(api->detach(owner)==N2_OK);
}
