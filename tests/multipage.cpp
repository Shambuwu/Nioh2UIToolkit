#include "module.hpp"
#include "pages.hpp"

namespace {
class Screen final : public host::PageBackend {
public:
    host::PageView shown;

    host::Effect show(const host::PageView& view) noexcept override {
        CHECK(!shown.key.visit);
        shown = view;
        return host::Effect::committed;
    }

    host::Effect hide(const host::Ticket& ticket) noexcept override {
        CHECK(shown.key.visit == ticket.visit && shown.key.owner == ticket.owner &&
              shown.key.mod == ticket.mod && shown.key.page == ticket.page);
        shown = {};
        return host::Effect::committed;
    }
};

void expect_settings(const host::PageView& view, bool enabled, uint32_t mode) {
    CHECK(view.data.controls.at("enabled").value == uint32_t(enabled));
    CHECK(view.data.controls.at("mode").value == mode);
}

void expect_controls(const host::PageView& view, const char* title,
                     const std::vector<std::string>& choices) {
    CHECK(view.data.title == title);
    CHECK(view.data.control_order == std::vector<std::string>({"enabled", "mode", "apply"}));
    CHECK(view.data.controls.at("enabled").kind == N2_TOGGLE);
    CHECK(view.data.controls.at("mode").kind == N2_CHOICE);
    CHECK(view.data.controls.at("mode").choices == choices);
    CHECK(view.data.controls.at("apply").kind == N2_BUTTON);
}

void switch_examples(Module& settings, const N2Api& api, const char* path) {
    using namespace host;
    Module palette(path);
    CHECK(palette.handle);
    const auto start = palette.get<N2Start>("n2_start_v1");
    const auto applied = palette.get<uint32_t (N2_CALL *)(void)>("test_palette");
    CHECK(start && applied && start(n2_query, &palette.owner) == N2_OK);
    CHECK(palette.owner && palette.owner != settings.owner && applied() == 0);

    Screen screen;
    std::vector<Ticket> pages;
    CHECK(catalogue(pages) == N2_OK && pages.size() == 3);
    const auto colors = pages[0], hints = pages[1], alerts = pages[2];
    CHECK(colors.mod == "demo.palette" && colors.owner == palette.owner && colors.page == "main");
    CHECK(hints.owner == settings.owner && hints.page == "hints");
    CHECK(alerts.owner == settings.owner && alerts.page == "alerts");

    CHECK(open_page(screen, hints) == N2_OK);
    const auto first = screen.shown.key;
    CHECK(activate(first, "enabled", 1) == N2_OK);
    CHECK(activate(first, "mode", 1) == N2_OK);
    CHECK(activate(first, "apply", 0) == N2_OK);
    CHECK(switch_page(screen, first, alerts) == SwitchResult::switched);
    const auto second = screen.shown.key;
    CHECK(second.page == alerts.page && second.visit && second.visit != first.visit);
    CHECK(activate(first, "apply", 0) == N2_MISSING);
    CHECK(activate(second, "apply", 0) == N2_OK);
    CHECK(activate(second, "enabled", 0) == N2_OK);
    CHECK(activate(second, "mode", 2) == N2_OK);
    CHECK(activate(second, "apply", 0) == N2_OK);

    // All three pages use "mode" and "apply". Only Palette can commit a color.
    CHECK(switch_page(screen, second, colors) == SwitchResult::switched);
    const auto color = screen.shown.key;
    CHECK(color.owner == palette.owner && color.visit && color.visit != second.visit);
    CHECK(api.detach(palette.owner) == N2_BUSY);
    CHECK(activate(color, "mode", 1) == N2_OK && applied() == 0);
    CHECK(activate(second, "apply", 0) == N2_MISSING && applied() == 0);
    CHECK(activate(color, "apply", 0) == N2_OK && applied() == 1);
    CHECK(activate(color, "mode", 0) == N2_OK);

    CHECK(switch_page(screen, color, hints) == SwitchResult::switched);
    const auto again = screen.shown.key;
    CHECK(again.owner == first.owner && again.page == first.page && again.visit != first.visit);
    expect_settings(screen.shown, true, 1);
    CHECK(switch_page(screen, first, alerts) == SwitchResult::refused);
    CHECK(back(screen, color) == N2_MISSING);
    CHECK(activate(first, "mode", 0) == N2_MISSING);
    CHECK(activate(color, "apply", 0) == N2_MISSING);
    CHECK(activate(again, "apply", 0) == N2_OK && applied() == 1);

    CHECK(switch_page(screen, again, colors) == SwitchResult::switched);
    const auto last = screen.shown.key;
    CHECK(last.owner == palette.owner && last.visit != color.visit);
    CHECK(api.detach(settings.owner) == N2_OK);
    settings.close();
    CHECK(switch_page(screen, last, hints) == SwitchResult::refused);
    CHECK(activate(again, "apply", 0) == N2_MISSING);
    CHECK(activate(color, "apply", 0) == N2_MISSING && applied() == 1);
    CHECK(activate(last, "apply", 0) == N2_OK && applied() == 0);
    CHECK(back(screen, last) == N2_OK && !screen.shown.key.visit);
    CHECK(api.detach(palette.owner) == N2_OK);
    palette.close();
    CHECK(activate(last, "apply", 0) == N2_MISSING);
    CHECK(catalogue(pages) == N2_OK && pages.empty() && close_if_idle());
}
}

int main(int argc, char** argv) {
    using namespace host;
    CHECK(argc == 2 || argc == 3);
    Module mod(argv[1]);
    CHECK(mod.handle);
    const auto start = mod.get<N2Start>("n2_start_v1");
    CHECK(start);

    const N2Api* api = nullptr;
    CHECK(n2_query(N2UI_VERSION, sizeof(N2Api), &api) == N2_OK);
    CHECK(start(n2_query, nullptr) == N2_INVALID);
    CHECK(start(n2_query, &mod.owner) == N2_OK && mod.owner);
    if (argc == 3) {
        switch_examples(mod, *api, argv[2]);
        return 0;
    }

    Screen screen;
    PageView current;
    std::vector<Ticket> pages;
    CHECK(catalogue(pages) == N2_OK && pages.size() == 2);
    const auto hints = pages[0];
    const auto alerts = pages[1];
    CHECK(hints.mod == "demo.settings" && hints.page == "hints" && hints.owner == mod.owner);
    CHECK(alerts.mod == hints.mod && alerts.page == "alerts" && alerts.owner == hints.owner);

    CHECK(open_page(screen, hints) == N2_OK);
    const auto first = screen.shown.key;
    expect_controls(screen.shown, "Hints", {"Compact", "Detailed"});
    expect_settings(screen.shown, false, 0);
    CHECK(activate(first, "enabled", 1) == N2_OK);
    CHECK(activate(first, "mode", 2) == N2_INVALID);
    CHECK(activate(first, "mode", 1) == N2_OK);
    CHECK(activate(first, "apply", 0) == N2_OK);
    CHECK(current_page(first, current) == N2_OK);
    expect_settings(current, true, 1);
    CHECK(open_page(screen, alerts) == N2_BUSY && api->detach(mod.owner) == N2_BUSY);
    CHECK(back(screen, first) == N2_OK);

    CHECK(open_page(screen, alerts) == N2_OK);
    const auto second = screen.shown.key;
    expect_controls(screen.shown, "Alerts", {"Quiet", "Priority", "All"});
    expect_settings(screen.shown, true, 1);
    CHECK(activate(first, "apply", 0) == N2_MISSING);
    CHECK(activate(first, "enabled", 0) == N2_MISSING);
    CHECK(back(screen, first) == N2_MISSING);
    CHECK(activate(second, "apply", 0) == N2_OK);
    CHECK(activate(second, "enabled", 0) == N2_OK);
    CHECK(activate(second, "mode", 2) == N2_OK);
    CHECK(activate(second, "apply", 0) == N2_OK);
    CHECK(back(screen, second) == N2_OK);

    CHECK(open_page(screen, hints) == N2_OK);
    const auto third = screen.shown.key;
    CHECK(third.visit != first.visit);
    expect_settings(screen.shown, true, 1);
    CHECK(activate(first, "mode", 0) == N2_MISSING);
    CHECK(activate(second, "enabled", 0) == N2_MISSING);
    CHECK(activate(third, "apply", 0) == N2_OK);
    CHECK(back(screen, third) == N2_OK);

    CHECK(api->detach(mod.owner) == N2_OK);
    mod.owner = 0;
    CHECK(catalogue(pages) == N2_OK && pages.empty());
    CHECK(open_page(screen, alerts) == N2_MISSING);
    CHECK(activate(third, "apply", 0) == N2_MISSING);
    CHECK(start(n2_query, &mod.owner) == N2_OK && mod.owner != hints.owner);
    CHECK(catalogue(pages) == N2_OK && pages.size() == 2);
    CHECK(open_page(screen, alerts) == N2_MISSING);
    CHECK(open_page(screen, pages[1]) == N2_OK);
    const auto final = screen.shown.key;
    expect_settings(screen.shown, false, 2);
    CHECK(activate(second, "apply", 0) == N2_MISSING);
    CHECK(back(screen, final) == N2_OK);

    CHECK(api->detach(mod.owner) == N2_OK);
    mod.close();
    CHECK(activate(final, "apply", 0) == N2_MISSING);
    CHECK(dispatch(final.owner, "alerts", "apply", 0) == N2_MISSING);
    CHECK(catalogue(pages) == N2_OK && pages.empty() && close_if_idle());
}
