#include "system_row_focus.hpp"

namespace host {
using Focus=RowSelection::Focus;

SystemRowFocus::SystemRowFocus(Root root,std::uintptr_t layout,const StockFocusRow* rows,
                               std::size_t count,StockFocusPair shared,bool wraps) noexcept
    : root_(root),layout_(layout),wraps_(wraps),owner_(std::this_thread::get_id()) {
    if (!root.generation || !root.borrowed || !layout || !rows || !count || count>capacity)
        return;
    bool inserted=false;
    std::size_t length=0;
    for (std::size_t i=0;i<count;++i) {
        const auto pair=rows[i].pair;
        if (pair.cursor<0 || pair.action<0) return;
        for (std::size_t j=0;j<i;++j)
            if (pair.cursor==rows[j].pair.cursor || pair.action==rows[j].pair.action) return;
        if (!rows[i].enabled) continue;
        if (pair==shared) {
            order_[length++]={pair,Focus::mods};
            inserted=true;
        }
        order_[length++]={pair,Focus::stock};
    }
    if (inserted) count_=length;
}

bool SystemRowFocus::matches(const FocusObservation& observation) const noexcept {
    return count_ && root_.generation==observation.root.generation &&
           root_.borrowed==observation.root.borrowed && layout_==observation.layout;
}

bool SystemRowFocus::fail() noexcept {
    phase_=Phase::unknown;
    current_=expected_=missing;
    return false;
}

std::size_t SystemRowFocus::locate(StockFocusPair pair,Focus focus) const noexcept {
    for (std::size_t i=0;i<count_;++i)
        if (order_[i].pair==pair && order_[i].focus==focus) return i;
    return missing;
}

std::size_t SystemRowFocus::step(std::size_t start,FocusMotion motion,bool stock_only) const noexcept {
    if (motion==FocusMotion::stationary) return start;
    auto candidate=static_cast<int>(start);
    const int direction=motion==FocusMotion::next?1:-1;
    const auto count=static_cast<int>(count_);
    do {
        candidate+=direction;
        if (candidate<0 || candidate==count) {
            if (!wraps_) return start;
            candidate=candidate<0?count-1:0;
        }
    } while (stock_only && order_[candidate].focus==Focus::mods);
    return static_cast<std::size_t>(candidate);
}

bool SystemRowFocus::anchor(const FocusObservation& actual,Focus focus) noexcept {
    if (!on_owner()) return false;
    if (phase_==Phase::observing || phase_==Phase::verifying || !matches(actual))
        return fail();
    current_=locate(actual.pair,focus);
    if (current_==missing) return fail();
    phase_=Phase::stable;
    return true;
}

bool SystemRowFocus::begin(const FocusObservation& before) noexcept {
    if (!on_owner()) return false;
    if (phase_!=Phase::stable || !matches(before) || !(order_[current_].pair==before.pair))
        return fail();
    phase_=Phase::observing;
    return true;
}

bool SystemRowFocus::pointer_during_tick(const FocusObservation& actual,Focus focus,
                                         FocusMotion navigation,RowConfirmation& confirmation) noexcept {
    if (!on_owner()) return false;
    auto next=missing;
    RowSelection selected{};
    if (phase_==Phase::observing && navigation==FocusMotion::stationary && matches(actual)) {
        next=locate(actual.pair,focus);
        if (next!=missing) {
            const auto& entry=order_[next];
            selected={root_,layout_,entry.pair.cursor,entry.pair.action,entry.focus,true};
        }
    }
    // Even an invalid hit must reach the guard: a shared stock pair could
    // otherwise look unchanged while its logical focus has changed.
    if (!confirmation.record_pointer(selected)) return fail();
    current_=next;
    return true;
}

bool SystemRowFocus::reconcile(FocusMotion motion,const FocusObservation& after,
                               StockFocusPair& required) noexcept {
    required={};
    if (!on_owner()) return false;
    if (phase_!=Phase::observing || !matches(after) ||
        (motion!=FocusMotion::stationary && motion!=FocusMotion::previous && motion!=FocusMotion::next))
        return fail();
    const auto native_start=locate(order_[current_].pair,Focus::stock);
    const auto native_end=step(native_start,motion,true);
    if (!(order_[native_end].pair==after.pair)) return fail();

    expected_=step(current_,motion,false);
    required=order_[expected_].pair;
    phase_=Phase::verifying;
    return true;
}

bool SystemRowFocus::settle(const FocusObservation& actual) noexcept {
    if (!on_owner()) return false;
    if (phase_!=Phase::verifying || !matches(actual) || !(order_[expected_].pair==actual.pair))
        return fail();
    current_=expected_;
    expected_=missing;
    phase_=Phase::stable;
    return true;
}

void SystemRowFocus::invalidate() noexcept {
    if (on_owner()) fail();
}

RowSelection SystemRowFocus::selection_during_tick(const FocusObservation& actual,
                                                   FocusMotion consumed) noexcept {
    if (!on_owner() || phase_!=Phase::observing || consumed!=FocusMotion::stationary ||
        !matches(actual)) return {};
    const auto& entry=order_[current_];
    if (!(entry.pair==actual.pair)) return {};
    return {root_,layout_,entry.pair.cursor,entry.pair.action,entry.focus,true};
}

RowSelection SystemRowFocus::selection(const FocusObservation& actual) noexcept {
    if (!on_owner() || phase_!=Phase::stable) return {};
    const auto& entry=order_[current_];
    if (!matches(actual) || !(entry.pair==actual.pair)) {
        fail();
        return {};
    }
    return {root_,layout_,entry.pair.cursor,entry.pair.action,entry.focus,true};
}

}

