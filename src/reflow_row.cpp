#include "reflow_row.hpp"
#include <algorithm>

namespace host {
namespace {
struct Operation {
    bool& busy;
    explicit Operation(bool& value) noexcept : busy(value) {busy=true;}
    ~Operation(){busy=false;}
};
}

ReflowRow::ReflowRow(RowBackend& row,ReflowBackend& positions,ReflowRoot root,
                     const ReflowTarget* plan,std::size_t count) noexcept
    : row_(row),positions_(positions),root_(root),reflow_(positions,root),
      owner_(std::this_thread::get_id()) {
    if (plan && count && count<=plan_.size()) {
        std::copy_n(plan,count,plan_.begin());
        count_=count;
    }
}

bool ReflowRow::available() const noexcept {
    return std::this_thread::get_id()==owner_ && !busy_ && count_ &&
           state_!=State::quarantined && state_!=State::retired;
}

bool ReflowRow::same_root(Root root) const noexcept {
    return root_.layout && root.generation && root.borrowed &&
           root.generation==root_.root.generation && root.borrowed==root_.root.borrowed;
}

bool ReflowRow::current() noexcept {
    if (positions_.current(root_)) return true;
    return quarantine();
}

bool ReflowRow::permits(Root root,RowEvent event) noexcept {
    if (!available() || !same_root(root)) return false;
    Operation operation(busy_);
    return current() && row_.permits(root,event) && current();
}

RowBackend::Handle ReflowRow::create_hidden(Root root) noexcept {
    if (!available() || !same_root(root) || state_!=State::fresh) return 0;
    Operation operation(busy_);
    if (!current()) return 0;
    handle_=row_.create_hidden(root);
    if (handle_) {
        if (handle_==root.borrowed || handle_==root_.layout) quarantine();
        else state_=State::hidden;
    }
    // A borrowed-root alias must remain visible to the host's alias check.
    return handle_;
}

Preparation ReflowRow::prepare(Handle handle,const char* label) noexcept {
    if (!available() || !matches(handle) || state_!=State::hidden) return Preparation::failed;
    Operation operation(busy_);
    return current()?row_.prepare(handle,label):Preparation::failed;
}

bool ReflowRow::visibility(Handle handle,bool show) noexcept {
    if (!available() || !matches(handle)) return false;
    Operation operation(busy_);
    if (!current()) return false;
    if (show) {
        if (state_!=State::hidden) return false;
        const auto reflow=reflow_.apply(plan_.data(),count_);
        if (reflow==ReflowResult::quarantined) return quarantine();
        if (reflow!=ReflowResult::applied) return false;
        if (!current()) return false;
        // Even failure may have shown the row. The host will request a hide.
        state_=State::may_be_visible;
        return row_.visibility(handle,true) && current();
    }
    if (state_==State::hidden) return true;
    if (state_!=State::may_be_visible || !row_.visibility(handle,false)) return quarantine();
    if (reflow_.finish(RowEvent::suspend)!=ReflowResult::restored) return quarantine();
    state_=State::hidden;
    return true;
}

bool ReflowRow::release(Handle handle) noexcept {
    if (!available() || !matches(handle) || state_!=State::hidden) return false;
    Operation operation(busy_);
    if (reflow_.finish(RowEvent::before_destroy)!=ReflowResult::restored || !current()) return quarantine();
    if (!row_.release(handle)) return quarantine();
    state_=State::retired;
    handle_=0;
    return true;
}
}

