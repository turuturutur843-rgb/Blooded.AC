#pragma once

#include "HandMenu.hpp"

#include <functional>
#include <string>
#include <vector>

namespace BloodedVR::Lesson {
    struct Step {
        std::string words;
        HandMenu::Mark mark;
        std::function<bool()> done;
        std::function<void()> begin;
        bool menu = true;
        double rest = 0.7;
    };

    std::string MenuButton();
    std::vector<Step> Steps();
}
