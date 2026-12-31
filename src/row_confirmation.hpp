#pragma once

#include "menu_row.hpp"
#include <thread>

namespace host {

// IDs in the stock cursor and stock action domains have independent meaning.
struct RowSelection {
    Root root{};
    std::uintptr_t layout{};
    int cursor{-1};
    int action{-1};
    enum class Focus { unknown, stock, mods } focus=Focus::unknown;
    bool enabled=false;
};

enum class ConfirmDecision { block, stock, mods };

// One guard per borrowed layout and root generation. Call from the adapter's
// owning UI thread. The adapter supplies fresh, reconciled focus snapshots.
class RowConfirmation {
public:
    class Tick {
    public:
        ~Tick() noexcept {
            if (guard_ && guard_->on_owner()) --guard_->depth_;
        }
        Tick(const Tick&)=delete;
        Tick& operator=(const Tick&)=delete;
    private:
        friend class RowConfirmation;
        explicit Tick(RowConfirmation* guard) noexcept : guard_(guard) {}
        RowConfirmation* guard_;
    };

    RowConfirmation(Root root,std::uintptr_t layout,int shared_cursor,int shared_action) noexcept
        : root_(root), layout_(layout), shared_cursor_(shared_cursor),
          shared_action_(shared_action), owner_(std::this_thread::get_id()) {}
    RowConfirmation(const RowConfirmation&)=delete;
    RowConfirmation& operator=(const RowConfirmation&)=delete;

    // Keep the scope alive across the stock tick, including its confirm calls.
    [[nodiscard]] Tick begin(const RowSelection& before) noexcept {
        if (!on_owner() || retired_) return Tick(nullptr);
        if (depth_==0) {
            before_=before;
            ambiguous_=!known(before);
            delivered_=false;
        } else {
            ambiguous_=true;
        }
        ++depth_;
        return Tick(this);
    }

    // Call at confirm entry, before forwarding or invoking an action. A
    // post-confirm snapshot is intentionally unnecessary: stock may leave System.
    [[nodiscard]] ConfirmDecision confirm(const RowSelection& now) noexcept {
        if (!on_owner() || retired_ || depth_!=1 || delivered_ || ambiguous_)
            return ConfirmDecision::block;
        delivered_=true;

        // Compare with tick entry or the last independently verified pointer
        // hit. Unsettled navigation must not authorize a confirmation.
        if (!known(now) || before_.focus!=now.focus || before_.cursor!=now.cursor ||
            before_.action!=now.action) return ConfirmDecision::block;

        return now.focus==RowSelection::Focus::mods?ConfirmDecision::mods:ConfirmDecision::stock;
    }

    // The adapter supplies RowBackend cleanup evidence. A failed, mismatched
    // or in-tick retirement permanently blocks use of this lease.
    [[nodiscard]] bool retire(Root root,std::uintptr_t layout,bool cleanup_confirmed) noexcept {
        if (!on_owner() || retired_) return false;
        retired_=true;
        return depth_==0 && matches(root,layout) && cleanup_confirmed;
    }

private:
    friend class SystemRowFocus;
    // Only SystemRowFocus may re-anchor a confirmation after a verified
    // pointer hit. A failed or late observation blocks the rest of the tick.
    bool record_pointer(const RowSelection& selected) noexcept {
        if (!on_owner()) return false;
        if (retired_ || depth_!=1 || delivered_ || ambiguous_ || !known(selected)) {
            if (depth_) ambiguous_=true;
            return false;
        }
        before_=selected;
        return true;
    }
    bool on_owner() const noexcept {return std::this_thread::get_id()==owner_;}
    bool matches(Root root,std::uintptr_t layout) const noexcept {
        return root_.generation && root_.borrowed && layout_ &&
            root.generation==root_.generation && root.borrowed==root_.borrowed && layout==layout_;
    }
    bool known(const RowSelection& sample) const noexcept {
        if (!matches(sample.root,sample.layout) || !sample.enabled ||
            sample.cursor<0 || sample.action<0 || shared_cursor_<0 || shared_action_<0)
            return false;
        if (sample.focus==RowSelection::Focus::stock) return true;
        return sample.focus==RowSelection::Focus::mods &&
            sample.cursor==shared_cursor_ && sample.action==shared_action_;
    }

    const Root root_;
    const std::uintptr_t layout_;
    const int shared_cursor_, shared_action_;
    const std::thread::id owner_;
    RowSelection before_{};
    unsigned depth_=0;
    bool ambiguous_=false;
    bool delivered_=false;
    bool retired_=false;
};

}

