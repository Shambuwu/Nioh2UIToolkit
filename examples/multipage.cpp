#include "n2module.h"
#include "n2ui.hpp"

#include <cstdio>

namespace {
const char* const hint_modes[] = {"Compact", "Detailed"};
const char* const alert_modes[] = {"Quiet", "Priority", "All"};

struct Settings {
    const char* page;
    const char* const* modes;
    bool enabled;
    uint32_t mode;
};

// Callback contexts live in the module until the host detaches.
Settings hints{"Hints", hint_modes, false, 0};
Settings alerts{"Alerts", alert_modes, true, 1};

void set_enabled(void* context, uint32_t value) {
    static_cast<Settings*>(context)->enabled = value != 0;
}

void set_mode(void* context, uint32_t value) {
    static_cast<Settings*>(context)->mode = value;
}

void apply(void* context, uint32_t) {
    const auto& settings = *static_cast<Settings*>(context);
    std::printf("%s applied: %s, %s\n", settings.page,
                settings.enabled ? "on" : "off", settings.modes[settings.mode]);
}
}

N2_ENTRY N2Result N2_CALL n2_start_v1(N2Query query, N2Owner* owner) {
    if (!owner) return N2_INVALID;

    const N2Element hint_controls[] = {
        {"enabled", "Show hints", N2_TOGGLE, uint32_t(hints.enabled), 0, nullptr,
         set_enabled, &hints},
        n2ui::choice("mode", "Detail", hint_modes, hints.mode, set_mode, &hints),
        n2ui::button("apply", "Apply hints", apply, &hints)
    };
    const N2Element alert_controls[] = {
        {"enabled", "Show alerts", N2_TOGGLE, uint32_t(alerts.enabled), 0, nullptr,
         set_enabled, &alerts},
        n2ui::choice("mode", "Filter", alert_modes, alerts.mode, set_mode, &alerts),
        n2ui::button("apply", "Apply alerts", apply, &alerts)
    };

    // v1 copies descriptors during attach. Both pages share one mod ID and owner.
    const N2Page pages[] = {{"hints", "Hints", 3, hint_controls},
                            {"alerts", "Alerts", 3, alert_controls}};
    return n2ui::connect(query, {"demo.settings", 2, pages}, *owner);
}
