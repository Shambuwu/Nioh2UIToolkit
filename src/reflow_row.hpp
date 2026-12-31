#pragma once

#include "stock_reflow.hpp"

namespace host {

// Adapter instances belong to one root/layout lease on the owning UI thread.
// The native backends must validate that identity in every operation.
class ReflowRow final : public RowBackend {
public:
    ReflowRow(RowBackend&,ReflowBackend&,ReflowRoot,const ReflowTarget*,std::size_t) noexcept;
    bool permits(Root,RowEvent) noexcept override;
    Handle create_hidden(Root) noexcept override;
    Preparation prepare(Handle,const char*) noexcept override;
    bool visibility(Handle,bool) noexcept override;
    bool release(Handle) noexcept override;

private:
    enum class State { fresh, hidden, may_be_visible, retired, quarantined };
    bool available() const noexcept;
    bool same_root(Root) const noexcept;
    bool current() noexcept;
    bool matches(Handle h) const noexcept {return h && h==handle_;}
    bool quarantine() noexcept {state_=State::quarantined;return false;}

    RowBackend& row_;
    ReflowBackend& positions_;
    const ReflowRoot root_;
    StockReflow reflow_;
    const std::thread::id owner_;
    std::array<ReflowTarget,StockReflow::capacity> plan_{};
    std::size_t count_=0;
    Handle handle_=0;
    State state_=State::fresh;
    bool busy_=false;
};

}

