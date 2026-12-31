#pragma once

#include "menu_row.hpp"
#include <array>
#include <cstddef>
#include <thread>

namespace host {

struct ReflowPosition {
    float x{},y{};
    bool operator==(const ReflowPosition& p) const noexcept {return x==p.x && y==p.y;}
};
struct ReflowRoot { Root root{}; std::uintptr_t layout{}; };
struct ReflowTarget { std::uintptr_t node{}; ReflowPosition target{}; };

struct ReflowBackend {
    // Every operation must validate the exact root generation, layout and node.
    // The synchronous UI phase must exclude competing writes and object reuse.
    virtual bool current(ReflowRoot) noexcept=0;
    virtual bool read(ReflowRoot,std::uintptr_t node,ReflowPosition&) noexcept=0;
    // Compare the expected position and validate node membership before writing.
    // False may mean the requested position was already written.
    virtual bool write_if(ReflowRoot,std::uintptr_t node,ReflowPosition expected,
                          ReflowPosition target) noexcept=0;
protected:
    ~ReflowBackend()=default;
};

enum class ReflowResult { refused, applied, restored, rolled_back, quarantined };

// Internal helper for one root/layout. Explicit restore on the owning UI
// thread is required; destruction performs no backend calls.
class StockReflow {
public:
    static constexpr std::size_t capacity=16;
    StockReflow(ReflowBackend& backend,ReflowRoot root) noexcept
        : backend_(backend),root_(root),owner_(std::this_thread::get_id()) {}
    StockReflow(const StockReflow&)=delete;
    StockReflow& operator=(const StockReflow&)=delete;

    ReflowResult apply(const ReflowTarget* targets,std::size_t count) noexcept;
    ReflowResult finish(RowEvent) noexcept;

private:
    struct Entry { ReflowTarget change{}; ReflowPosition original{}; };
    enum class State { clean, changed, retired, quarantined };
    bool on_owner() const noexcept {return std::this_thread::get_id()==owner_;}
    bool valid_root() noexcept;
    bool read(const Entry&,ReflowPosition&) noexcept;
    bool matches(std::size_t count,bool expect_target) noexcept;
    ReflowResult restore(std::size_t attempted,ReflowResult success) noexcept;
    ReflowResult quarantine() noexcept {state_=State::quarantined;return ReflowResult::quarantined;}

    ReflowBackend& backend_;
    const ReflowRoot root_;
    const std::thread::id owner_;
    std::array<Entry,capacity> entries_{};
    std::size_t count_=0;
    State state_=State::clean;
    bool busy_=false;
};

}

