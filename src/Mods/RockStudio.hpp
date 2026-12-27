#pragma once

#include "RockPlan.hpp"
#include "RockShapes.hpp"
#include "RockSkin.hpp"

#include <memory>
#include <string>
#include <vector>

namespace BloodedVR::RockStudio {
    inline constexpr const char* kText = "Text";

    struct Site {
        Rock::Grid grid;
        Rock::Facing facing;
        std::vector<Rock::Cell> core;
    };

    struct Order {
        std::string name;
        std::string text;
        Rock::Room room;
        int turn = 0;
        int thickness = 0;
        std::shared_ptr<const Site> asteroid;

        bool operator==(const Order&) const = default;
    };

    struct Made {
        Order order;
        int version = 0;
        Rock::Blocks blocks;
        Rock::Box box;
        Rock::Skin skin;
        std::string problem;
        bool cut = false;
    };

    std::vector<std::string> Names();
    std::string Picked();
    void Pick(const std::string& name);
    std::string Text();
    void SetText(const std::string& text);
    void Reload();
    std::shared_ptr<const Made> Make(const Order& order);
}
