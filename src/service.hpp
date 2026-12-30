#pragma once
#include "n2ui.h"
#include <map>
#include <string>
#include <vector>

namespace host {
bool close_if_idle() noexcept;
struct Control {
    std::string label;
    uint32_t kind, value;
    std::vector<std::string> choices;
};
struct Page {
    std::vector<std::string> control_order;
    std::string title;
    std::map<std::string, Control> controls;
};
struct Model {
    std::vector<std::string> page_order;
    std::string id;
    std::map<std::string, Page> pages;
};
Model snapshot(N2Owner owner);
N2Result dispatch(N2Owner, const char *page, const char *element, uint32_t value) noexcept;
}
extern "C" N2Result n2_query(uint32_t, uint32_t, const N2Api **) noexcept;
