#include "stock_reflow.hpp"
#include <cmath>

namespace host {
namespace {
bool finite(ReflowPosition p) noexcept {return std::isfinite(p.x) && std::isfinite(p.y);}
struct Operation {
    bool& busy;
    explicit Operation(bool& value) noexcept : busy(value) {busy=true;}
    ~Operation(){busy=false;}
};
}

bool StockReflow::valid_root() noexcept {
    return root_.root.generation && root_.root.borrowed && root_.layout && backend_.current(root_);
}

bool StockReflow::read(const Entry& entry,ReflowPosition& position) noexcept {
    return valid_root() && backend_.read(root_,entry.change.node,position) && finite(position);
}

bool StockReflow::matches(std::size_t count,bool expect_target) noexcept {
    for (std::size_t i=0;i<count;++i) {
        ReflowPosition value{};
        const auto& entry=entries_[i];
        const auto expected=expect_target?entry.change.target:entry.original;
        if (!read(entry,value) || !(value==expected)) return false;
    }
    return valid_root();
}

ReflowResult StockReflow::restore(std::size_t attempted,ReflowResult success) noexcept {
    while (attempted) {
        const auto& entry=entries_[--attempted];
        ReflowPosition value{};
        if (!read(entry,value)) return quarantine();
        if (value==entry.original) continue;
        if (!(value==entry.change.target) || !valid_root()) return quarantine();

        // A failed status is ambiguous. Only a verified original position
        // permits continuation. Never retry a failed restoration.
        backend_.write_if(root_,entry.change.node,value,entry.original);
        if (!read(entry,value) || !(value==entry.original)) return quarantine();
    }
    if (!matches(count_,false)) return quarantine();
    count_=0;
    state_=State::clean;
    return success;
}

ReflowResult StockReflow::apply(const ReflowTarget* targets,std::size_t count) noexcept {
    if (!on_owner() || busy_) return ReflowResult::refused;
    if (state_==State::quarantined) return ReflowResult::quarantined;
    if (state_!=State::clean || !targets || !count || count>capacity) return ReflowResult::refused;
    Operation operation(busy_);
    if (!valid_root()) return quarantine();

    for (std::size_t i=0;i<count;++i) {
        if (!targets[i].node || !finite(targets[i].target)) return ReflowResult::refused;
        for (std::size_t j=0;j<i;++j)
            if (targets[j].node==targets[i].node) return ReflowResult::refused;
        entries_[i].change=targets[i];
    }
    for (std::size_t i=0;i<count;++i)
        if (!read(entries_[i],entries_[i].original))
            return valid_root()?ReflowResult::refused:quarantine();

    count_=count;
    for (std::size_t i=0;i<count_;++i) {
        const auto& entry=entries_[i];
        if (entry.original==entry.change.target) continue;
        if (!valid_root()) return quarantine();
        const bool written=backend_.write_if(root_,entry.change.node,entry.original,entry.change.target);
        ReflowPosition value{};
        // Include this node in rollback even if the writer returned false.
        if (!written || !read(entry,value) || !(value==entry.change.target))
            return restore(i+1,ReflowResult::rolled_back);
    }
    if (!matches(count_,true)) return restore(count_,ReflowResult::rolled_back);
    state_=State::changed;
    return ReflowResult::applied;
}

ReflowResult StockReflow::finish(RowEvent event) noexcept {
    if (!on_owner() || busy_) return ReflowResult::refused;
    if (state_==State::quarantined) return ReflowResult::quarantined;
    if (state_==State::retired || (event!=RowEvent::suspend && event!=RowEvent::before_destroy))
        return ReflowResult::refused;
    Operation operation(busy_);
    if (!valid_root()) return quarantine();
    if (state_==State::changed && restore(count_,ReflowResult::restored)!=ReflowResult::restored)
        return ReflowResult::quarantined;
    if (event==RowEvent::before_destroy) state_=State::retired;
    return ReflowResult::restored;
}
}

