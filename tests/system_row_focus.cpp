#include "system_row_focus.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

#define CHECK(e) do { if (!(e)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#e); std::abort(); } } while(false)

using namespace host;
using Focus=RowSelection::Focus;
constexpr Root root{11,29};
constexpr std::uintptr_t layout=52;
constexpr StockFocusRow stock[]={
    {{14,30},true},{{3,26},true},{{21,17},true},
    {{6,55},true},{{15,71},true},{{9,49},true}
};
constexpr std::size_t stock_count=sizeof stock/sizeof *stock;

FocusObservation observation(StockFocusPair pair) {return {root,layout,pair};}

ConfirmDecision confirm_selection(RowConfirmation& guard,SystemRowFocus& focus,
                                  const FocusObservation& actual) {
    const auto tick=guard.begin(focus.selection(actual));
    const auto decision=guard.confirm(focus.selection(actual));
    CHECK(guard.confirm(focus.selection(actual))==ConfirmDecision::block);
    return decision;
}

std::size_t advance(std::size_t from,int direction,std::size_t length,bool wraps) {
    int index=static_cast<int>(from)+direction;
    const auto size=static_cast<int>(length);
    if (wraps) index=(index+size)%size;
    else index=std::clamp(index,0,size-1);
    return static_cast<std::size_t>(index);
}

FocusMotion intended(int direction) {
    if (direction<0) return FocusMotion::previous;
    if (direction>0) return FocusMotion::next;
    return FocusMotion::stationary;
}

void exhaustive() {
    struct Expected {StockFocusPair pair;Focus focus;};
    unsigned transitions=0;
    for (unsigned mask=1;mask<(1u<<stock_count);++mask) {
        for (unsigned shared_index=0;shared_index<stock_count;++shared_index) {
            if (!(mask&(1u<<shared_index))) continue;
            for (const bool wraps : {false,true}) {
                StockFocusRow rows[stock_count]{};
                std::vector<StockFocusPair> native;
                std::vector<Expected> logical;
                for (unsigned i=0;i<stock_count;++i) {
                    rows[i]={stock[i].pair,(mask&(1u<<i))!=0};
                    if (!rows[i].enabled) continue;
                    native.push_back(rows[i].pair);
                    if (i==shared_index) logical.push_back({rows[i].pair,Focus::mods});
                    logical.push_back({rows[i].pair,Focus::stock});
                }
                const auto shared=rows[shared_index].pair;
                SystemRowFocus focus(root,layout,rows,stock_count,shared,wraps);
                RowConfirmation guard(root,layout,shared.cursor,shared.action);

                for (std::size_t start=0;start<logical.size();++start) {
                    for (int direction : {-1,0,1}) {
                        const auto& before=logical[start];
                        const auto it=std::find(native.begin(),native.end(),before.pair);
                        CHECK(it!=native.end());
                        const auto position=static_cast<std::size_t>(it-native.begin());
                        const auto native_end=native[advance(position,direction,native.size(),wraps)];
                        const auto expected=logical[advance(start,direction,logical.size(),wraps)];

                        CHECK(focus.anchor(observation(before.pair),before.focus));
                        CHECK(focus.begin(observation(before.pair)));
                        CHECK(confirm_selection(guard,focus,observation(before.pair))==ConfirmDecision::block);
                        StockFocusPair required;
                        CHECK(focus.reconcile(intended(direction),observation(native_end),required));
                        CHECK(required==expected.pair && !focus.selection(observation(required)).enabled);

                        CHECK(focus.settle(observation(required)));
                        auto selected=focus.selection(observation(required));
                        CHECK(selected.cursor==expected.pair.cursor && selected.action==expected.pair.action &&
                              selected.focus==expected.focus && selected.enabled);
                        CHECK(confirm_selection(guard,focus,observation(required))==
                              (expected.focus==Focus::mods?ConfirmDecision::mods:ConfirmDecision::stock));
                        ++transitions;
                    }
                }
            }
        }
    }
    CHECK(transitions==5184);
    std::printf("%u verified stock/logical transitions\n",transitions);
}

void repeats_and_confirmation() {
    using Decision=ConfirmDecision;
    const auto a=stock[0].pair, shared=stock[1].pair, b=stock[2].pair;
    SystemRowFocus focus(root,layout,stock,3,shared,true);
    RowConfirmation guard(root,layout,shared.cursor,shared.action);
    CHECK(focus.anchor(observation(a),Focus::stock));
    struct Sample {StockFocusPair before, after, required; Focus logical;};
    const Sample sequence[]={
        {a,shared,shared,Focus::mods},
        {shared,b,shared,Focus::stock},
        {shared,b,b,Focus::stock},
        {b,a,a,Focus::stock}
    };
    for (unsigned pass=0;pass<5;++pass) {
        for (const auto& s:sequence) {
            const auto tick=guard.begin(focus.selection(observation(s.before)));
            StockFocusPair required;
            CHECK(focus.begin(observation(s.before)));
            CHECK(focus.reconcile(FocusMotion::next,observation(s.after),required));
            CHECK(required==s.required);
            CHECK(focus.settle(observation(required)));
            CHECK(focus.selection(observation(required)).focus==s.logical);
            CHECK(guard.confirm(focus.selection(observation(required)))==Decision::block);
        }
        CHECK(confirm_selection(guard,focus,observation(a))==Decision::stock);
    }
    // A verified pointer hit may anchor Mods directly, but it does not alter
    // the shared native pair or authorize a stock confirm at that same index.
    CHECK(focus.anchor(observation(shared),Focus::mods));
    CHECK(confirm_selection(guard,focus,observation(shared))==Decision::mods);
    CHECK(focus.anchor(observation(shared),Focus::stock));
    CHECK(confirm_selection(guard,focus,observation(shared))==Decision::stock);
}

void in_tick_confirmation() {
    const auto shared=stock[1].pair;
    const auto at=observation(shared);
    SystemRowFocus focus(root,layout,stock,3,shared,true);
    RowConfirmation guard(root,layout,shared.cursor,shared.action);
    CHECK(!focus.selection_during_tick(at,FocusMotion::stationary).enabled);

    for (auto which : {Focus::mods,Focus::stock}) {
        CHECK(focus.anchor(at,which));
        const auto tick=guard.begin(focus.selection(at));
        CHECK(focus.begin(at));
        CHECK(!focus.selection(at).enabled); // Ordinary selection remains blocked mid-tick.
        const auto selected=focus.selection_during_tick(at,FocusMotion::stationary);
        CHECK(selected.enabled && selected.focus==which);
        CHECK(guard.confirm(selected)==(which==Focus::mods?ConfirmDecision::mods:ConfirmDecision::stock));
        CHECK(guard.confirm(selected)==ConfirmDecision::block);
        StockFocusPair required;
        CHECK(focus.reconcile(FocusMotion::stationary,at,required) && required==shared);
        CHECK(!focus.selection_during_tick(at,FocusMotion::stationary).enabled);
        CHECK(focus.settle(at));
    }

    for (unsigned i=0;i<9;++i) {
        CHECK(focus.anchor(at,Focus::mods));
        const auto tick=guard.begin(focus.selection(at));
        CHECK(focus.begin(at));
        auto sample=at;
        auto motion=FocusMotion::stationary;
        if (i==0) motion=FocusMotion::unknown;
        if (i==1) motion=FocusMotion::previous;
        if (i==2) motion=FocusMotion::next;
        if (i==3) ++sample.root.generation;
        if (i==4) ++sample.root.borrowed;
        if (i==5) ++sample.layout;
        if (i==6) ++sample.pair.cursor;
        if (i==7) ++sample.pair.action;
        if (i==8) motion=static_cast<FocusMotion>(99);
        CHECK(guard.confirm(focus.selection_during_tick(sample,motion))==ConfirmDecision::block);
        focus.invalidate();
    }
    CHECK(focus.anchor(at,Focus::mods));
    {
        const auto tick=guard.begin(focus.selection(at));
        CHECK(focus.begin(at));
        std::thread foreign([&]{
            CHECK(!focus.selection_during_tick(at,FocusMotion::stationary).enabled);
        });
        foreign.join();
        const auto nested=guard.begin({});
        CHECK(guard.confirm(focus.selection_during_tick(at,FocusMotion::stationary))==ConfirmDecision::block);
    }
    focus.invalidate();
}

void pointer_in_tick() {
    const auto a=stock[0].pair, shared=stock[1].pair, b=stock[2].pair;
    SystemRowFocus focus(root,layout,stock,3,shared,true);
    RowConfirmation guard(root,layout,shared.cursor,shared.action);
    const auto at=observation(a), mod=observation(shared), other=observation(b);

    // A verified hover may select Mods or a stock row during the same
    // native tick. The two logical rows can even share one stock pair.
    struct Hit { FocusObservation actual; Focus logical; ConfirmDecision decision; };
    const Hit hits[]={{mod,Focus::mods,ConfirmDecision::mods},
                      {mod,Focus::stock,ConfirmDecision::stock},
                      {other,Focus::stock,ConfirmDecision::stock}};
    for (const auto& hit:hits) {
        CHECK(focus.anchor(at,Focus::stock));
        const auto tick=guard.begin(focus.selection(at));
        CHECK(focus.begin(at));
        CHECK(focus.pointer_during_tick(hit.actual,hit.logical,FocusMotion::stationary,guard));
        const auto selected=focus.selection_during_tick(hit.actual,FocusMotion::stationary);
        CHECK(selected.enabled && selected.focus==hit.logical);
        CHECK(guard.confirm(selected)==hit.decision);
        CHECK(guard.confirm(selected)==ConfirmDecision::block);
        StockFocusPair required;
        CHECK(focus.reconcile(FocusMotion::stationary,hit.actual,required));
        CHECK(required==hit.actual.pair && focus.settle(hit.actual));
        CHECK(focus.selection(hit.actual).focus==hit.logical);
    }

    // Unknown ordering, stale objects, mismatched pairs, or an unverified
    // logical row poison the whole tick, even if the old pair still matches.
    for (int i=0;i<10;++i) {
        CHECK(focus.anchor(at,Focus::stock));
        const auto before=focus.selection(at);
        const auto tick=guard.begin(before);
        CHECK(focus.begin(at));
        auto sample=mod;
        auto logical=Focus::mods;
        auto motion=FocusMotion::stationary;
        if (i==0) motion=FocusMotion::previous;
        if (i==1) motion=FocusMotion::next;
        if (i==2) motion=FocusMotion::unknown;
        if (i==3) motion=static_cast<FocusMotion>(99);
        if (i==4) ++sample.root.generation;
        if (i==5) ++sample.root.borrowed;
        if (i==6) ++sample.layout;
        if (i==7) ++sample.pair.action;
        if (i==8) {sample=other; logical=Focus::mods;}
        if (i==9) logical=Focus::unknown;
        CHECK(!focus.pointer_during_tick(sample,logical,motion,guard));
        CHECK(guard.confirm(before)==ConfirmDecision::block);
        CHECK(!focus.selection_during_tick(at,FocusMotion::stationary).enabled);
    }

    CHECK(focus.anchor(at,Focus::stock));
    {
        const auto tick=guard.begin(focus.selection(at));
        CHECK(focus.begin(at));
        RowConfirmation wrong(Root{99,29},layout,shared.cursor,shared.action);
        CHECK(!focus.pointer_during_tick(mod,Focus::mods,FocusMotion::stationary,wrong));
        CHECK(guard.confirm({})==ConfirmDecision::block);
    }
    CHECK(focus.anchor(at,Focus::stock));
    {
        const auto tick=guard.begin(focus.selection(at));
        CHECK(focus.begin(at));
        std::thread foreign([&]{
            CHECK(!focus.pointer_during_tick(mod,Focus::mods,FocusMotion::stationary,guard));
        });
        foreign.join();
        CHECK(focus.pointer_during_tick(mod,Focus::mods,FocusMotion::stationary,guard));
        const auto chosen=focus.selection_during_tick(mod,FocusMotion::stationary);
        CHECK(guard.confirm(chosen)==ConfirmDecision::mods);
        CHECK(!focus.pointer_during_tick(mod,Focus::stock,FocusMotion::stationary,guard));
    }
    focus.invalidate();
    CHECK(focus.anchor(at,Focus::stock));
    {
        const auto tick=guard.begin(focus.selection(at));
        CHECK(focus.begin(at));
        const auto nested=guard.begin({});
        CHECK(!focus.pointer_during_tick(mod,Focus::mods,FocusMotion::stationary,guard));
        CHECK(guard.confirm({})==ConfirmDecision::block);
    }
}

void refusals_and_reentry() {
    const auto a=stock[0].pair, shared=stock[1].pair, b=stock[2].pair;
    const auto before=observation(a), native=observation(shared);
    SystemRowFocus focus(root,layout,stock,3,shared,true);
    RowConfirmation guard(root,layout,shared.cursor,shared.action);
    StockFocusPair required;

    CHECK(!focus.selection(before).enabled);
    CHECK(!focus.anchor(before,Focus::mods));
    CHECK(!focus.anchor(before,Focus::unknown));
    CHECK(focus.anchor(before,Focus::stock));
    std::thread foreign([&]{
        StockFocusPair ignored;
        CHECK(!focus.selection(before).enabled && !focus.anchor(before,Focus::stock));
        CHECK(!focus.begin(before) && !focus.reconcile(FocusMotion::next,native,ignored));
        CHECK(!focus.settle(native));
        focus.invalidate();
    });
    foreign.join();
    CHECK(focus.selection(before).enabled && confirm_selection(guard,focus,before)==ConfirmDecision::stock);

    for (unsigned mismatch=0;mismatch<7;++mismatch) {
        CHECK(focus.anchor(before,Focus::stock));
        CHECK(focus.begin(before));
        auto bad=native;
        FocusMotion motion=FocusMotion::next;
        if (mismatch==0) ++bad.root.generation;
        if (mismatch==1) ++bad.root.borrowed;
        if (mismatch==2) ++bad.layout;
        if (mismatch==3) bad.pair={shared.cursor,a.action};
        if (mismatch==4) bad.pair=b;
        if (mismatch==5) motion=FocusMotion::unknown;
        if (mismatch==6) motion=static_cast<FocusMotion>(99);
        CHECK(!focus.reconcile(motion,bad,required) && required.cursor==-1);
        CHECK(!focus.settle(native) && confirm_selection(guard,focus,before)==ConfirmDecision::block);
    }
    CHECK(focus.anchor(before,Focus::stock));
    CHECK(!focus.begin(observation(b)));
    CHECK(focus.anchor(before,Focus::stock) && focus.begin(before));
    CHECK(!focus.begin(before) && !focus.reconcile(FocusMotion::next,native,required));
    CHECK(focus.anchor(before,Focus::stock) && focus.begin(before));
    CHECK(!focus.anchor(native,Focus::mods) && !focus.selection(before).enabled);

    CHECK(focus.anchor(before,Focus::stock) && focus.begin(before));
    CHECK(focus.reconcile(FocusMotion::next,native,required));
    CHECK(!focus.settle(observation(b)) && !focus.selection(before).enabled);
    CHECK(!focus.settle(native));
    CHECK(focus.anchor(before,Focus::stock) && focus.begin(before));
    CHECK(focus.reconcile(FocusMotion::next,native,required));
    focus.invalidate();
    CHECK(!focus.settle(native) && confirm_selection(guard,focus,before)==ConfirmDecision::block);

    StockFocusRow invalid[3]{stock[0],stock[1],stock[2]};
    invalid[1].enabled=false;
    SystemRowFocus without_shared(root,layout,invalid,3,shared,true);
    CHECK(!without_shared.anchor(before,Focus::stock));
    invalid[1].enabled=true;
    invalid[1].pair.cursor=a.cursor;
    SystemRowFocus duplicate_cursor(root,layout,invalid,3,invalid[1].pair,true);
    CHECK(!duplicate_cursor.anchor(before,Focus::stock));
    invalid[1].pair={shared.cursor,a.action};
    SystemRowFocus duplicate_action(root,layout,invalid,3,invalid[1].pair,true);
    CHECK(!duplicate_action.anchor(before,Focus::stock));
    SystemRowFocus invalid_size(root,layout,invalid,SystemRowFocus::capacity+1,shared,true);
    CHECK(!invalid_size.anchor(before,Focus::stock));
    StockFocusRow disabled[3]{stock[0],stock[1],stock[2]};
    disabled[2].enabled=false;
    SystemRowFocus disabled_row(root,layout,disabled,3,shared,true);
    CHECK(!disabled_row.anchor(observation(b),Focus::stock));

    CHECK(focus.anchor(native,Focus::mods));
    {
        const auto tick=guard.begin(focus.selection(native));
        auto replaced=native;
        ++replaced.root.generation;
        CHECK(guard.confirm(focus.selection(replaced))==ConfirmDecision::block);
        CHECK(!focus.selection(native).enabled);
    }
    CHECK(focus.anchor(native,Focus::mods));
    {
        const auto tick=guard.begin(focus.selection(native));
        CHECK(guard.confirm(focus.selection(observation(b)))==ConfirmDecision::block);
        CHECK(!focus.selection(native).enabled);
    }
}

int main(int argc,char** argv) {
    CHECK(argc==2);
    const std::string_view scenario=argv[1];
    if (scenario=="exhaustive") exhaustive();
    else if (scenario=="repeats") repeats_and_confirmation();
    else if (scenario=="in-tick") in_tick_confirmation();
    else if (scenario=="pointer-in-tick") pointer_in_tick();
    else if (scenario=="refuse") refusals_and_reentry();
    else CHECK(false);
}
