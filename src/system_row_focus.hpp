#pragma once

#include "row_confirmation.hpp"
#include <array>
#include <cstddef>

namespace host {

struct StockFocusPair {
    int cursor{-1};
    int action{-1};
    bool operator==(const StockFocusPair& other) const noexcept {
        return cursor==other.cursor && action==other.action;
    }
};
struct StockFocusRow {
    StockFocusPair pair{};
    bool enabled=false;
};
struct FocusObservation {
    Root root{};
    std::uintptr_t layout{};
    StockFocusPair pair{};
};
enum class FocusMotion { stationary, previous, next, unknown };

// One immutable, verified stock order per root/layout and owning UI thread.
// The adapter supplies fresh samples and independently verified input intent.
class SystemRowFocus {
public:
    static constexpr std::size_t capacity=16;
    SystemRowFocus(Root root,std::uintptr_t layout,const StockFocusRow* rows,
                   std::size_t count,StockFocusPair shared,bool wraps) noexcept;
    SystemRowFocus(const SystemRowFocus&)=delete;
    SystemRowFocus& operator=(const SystemRowFocus&)=delete;

    // A caller-established focus, for example a verified pointer hit. The
    // shared native pair alone cannot establish whether stock or Mods has focus.
    [[nodiscard]] bool anchor(const FocusObservation&,RowSelection::Focus) noexcept;
    [[nodiscard]] bool begin(const FocusObservation&) noexcept;
    // After a verified native pointer hit, sample the actual stock pair and
    // identify the logical row from that hit. Navigation must be independently
    // stationary since begin() or the last verified pointer hit. Re-anchor
    // the confirmation guard in the same tick; any uncertainty blocks it.
    [[nodiscard]] bool pointer_during_tick(const FocusObservation&,RowSelection::Focus,
                                          FocusMotion,RowConfirmation&) noexcept;
    [[nodiscard]] bool reconcile(FocusMotion,const FocusObservation&,StockFocusPair& required) noexcept;
    [[nodiscard]] bool settle(const FocusObservation&) noexcept;
    void invalidate() noexcept;
    // Convert a fresh verified sample at the confirmation boundary.
    [[nodiscard]] RowSelection selection(const FocusObservation&) noexcept;
    // During the stock tick, selection() is deliberately unavailable.
    // The adapter may use this at confirm entry ONLY if it independently
    // verified no unrecorded navigation or pointer-focus change since the
    // last anchor (begin() or pointer_during_tick()).
    // Unknown or any movement must be passed as non-stationary and is blocked.
    [[nodiscard]] RowSelection selection_during_tick(const FocusObservation&,FocusMotion) noexcept;

private:
    enum class Phase { unknown, stable, observing, verifying };
    struct Entry {
        StockFocusPair pair{};
        RowSelection::Focus focus=RowSelection::Focus::unknown;
    };
    static constexpr std::size_t missing=capacity+1;
    bool on_owner() const noexcept {return std::this_thread::get_id()==owner_;}
    bool matches(const FocusObservation&) const noexcept;
    bool fail() noexcept;
    std::size_t locate(StockFocusPair,RowSelection::Focus) const noexcept;
    std::size_t step(std::size_t,FocusMotion,bool stock_only) const noexcept;

    const Root root_;
    const std::uintptr_t layout_;
    const bool wraps_;
    const std::thread::id owner_;
    std::array<Entry,capacity+1> order_{};
    std::size_t count_=0, current_=missing, expected_=missing;
    Phase phase_=Phase::unknown;
};

}

