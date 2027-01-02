#pragma once

#include "Canvas.hpp"
#include "HandMenu.hpp"
#include "Palette.hpp"

#include <functional>
#include <vector>

namespace BloodedVR::Coach {
    inline constexpr float kHeight = 86.0f;
    inline constexpr std::size_t kMostChoices = 3;

    std::vector<Canvas::Rect> Paint(Canvas::Painter& paint, const HandMenu::Card& card, const Palette::Look& look, float width, double now, const std::function<float(int)>& pressed);
}
