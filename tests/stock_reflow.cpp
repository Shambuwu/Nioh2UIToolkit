#include "stock_reflow.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string_view>
using namespace host;
using Result=ReflowResult;
#define CHECK(v) do {if (!(v)) {std::fprintf(stderr,"line %d: %s\n",__LINE__,#v);std::abort();}}while(false)
constexpr ReflowRoot root{{4,10},20};
constexpr ReflowPosition p1{1,2},p2{3,4};
constexpr ReflowTarget plan[]={{31,{1,9}},{32,{3,10}}};

struct Backend final : ReflowBackend {
    ReflowPosition pos[2]{p1,p2};
    std::array<std::uintptr_t,8> order{};
    unsigned calls=0, fail_on=0, replace_on=0;
    bool effect=false, valid=true, foreign=false, invalid_read=false;
    StockReflow* reenter=nullptr;

    bool current(ReflowRoot a) noexcept override {
        return valid && a.root.generation==4 && a.root.borrowed==10 && a.layout==20;
    }
    bool read(ReflowRoot a,std::uintptr_t node,ReflowPosition& out) noexcept override {
        if (!current(a) || node<31 || node>32 || (foreign && node==32) || invalid_read) return false;
        out=pos[node-31];
        return true;
    }
    bool write_if(ReflowRoot a,std::uintptr_t node,ReflowPosition expected,ReflowPosition target) noexcept override {
        CHECK(current(a) && node>=31 && node<=32 && !(foreign && node==32));
        CHECK(pos[node-31]==expected);
        CHECK(calls<order.size());
        order[calls++]=node;
        if (reenter) {
            CHECK(reenter->finish(RowEvent::suspend)==Result::refused);
            CHECK(reenter->apply(plan,2)==Result::refused);
        }
        if (calls!=fail_on || effect) pos[node-31]=target;
        if (calls==replace_on) valid=false;
        return calls!=fail_on;
    }
    bool original() const noexcept {return pos[0]==p1 && pos[1]==p2;}
};

int main(int argc,char** argv) {
    CHECK(argc==2);
    std::string_view which=argv[1];
    Backend b;
    StockReflow move(b,root);
    if (which=="normal") {
        b.reenter=&move;
        std::thread wrong([&]{CHECK(move.apply(plan,2)==Result::refused);});
        wrong.join();
        CHECK(!b.calls);
        CHECK(move.apply(plan,2)==Result::applied && b.calls==2);
        CHECK(move.apply(plan,2)==Result::refused);
        CHECK(move.finish(RowEvent::suspend)==Result::restored && b.original());
        CHECK(b.calls==4 && b.order[2]==32 && b.order[3]==31);
        CHECK(move.apply(plan,2)==Result::applied && b.calls==6);
        CHECK(move.finish(RowEvent::before_destroy)==Result::restored && b.original());
        CHECK(move.apply(plan,2)==Result::refused && b.calls==8);
    } else if (which=="before" || which=="after") {
        b.fail_on=2;
        b.effect=which=="after";
        CHECK(move.apply(plan,2)==Result::rolled_back && b.original());
        CHECK(b.calls==(b.effect?4u:3u));
        CHECK(b.order[b.calls-1]==31);
    } else if (which=="stale" || which=="drift" || which=="read") {
        if (which=="stale") b.replace_on=1;
        if (which=="stale") CHECK(move.apply(plan,2)==Result::quarantined && b.calls==1);
        else {
            CHECK(move.apply(plan,2)==Result::applied);
            if (which=="drift") b.pos[1]={99,99};
            else b.invalid_read=true;
            CHECK(move.finish(RowEvent::before_destroy)==Result::quarantined && b.calls==2);
        }
        const auto calls=b.calls;
        CHECK(move.finish(RowEvent::before_destroy)==Result::quarantined && b.calls==calls);
    } else if (which=="restore-before" || which=="restore-after") {
        CHECK(move.apply(plan,2)==Result::applied);
        b.fail_on=3;
        b.effect=which=="restore-after";
        const auto result=move.finish(RowEvent::suspend);
        CHECK(result==(b.effect?Result::restored:Result::quarantined));
        CHECK(b.calls==(b.effect?4u:3u));
        if (b.effect) CHECK(b.original());
        else CHECK(move.finish(RowEvent::before_destroy)==Result::quarantined && b.calls==3);
    } else if (which=="invalid") {
        auto duplicate=plan[0];
        const ReflowTarget duplicates[]={plan[0],duplicate};
        const ReflowTarget nan_node{31,{std::numeric_limits<float>::quiet_NaN(),2}};
        CHECK(move.apply(duplicates,2)==Result::refused);
        CHECK(move.apply(&nan_node,1)==Result::refused);
        CHECK(move.apply(plan,17)==Result::refused);
        b.foreign=true;
        CHECK(move.apply(plan,2)==Result::refused && !b.calls && b.original());
    } else CHECK(false);
}
