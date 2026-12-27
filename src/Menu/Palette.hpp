#pragma once

#include "Canvas.hpp"

#include <string>

namespace BloodedVR::Palette {
    struct Look {
        Canvas::Colour back;
        Canvas::Colour panel;
        Canvas::Colour row;
        Canvas::Colour accent;
        Canvas::Colour onAccent;
        Canvas::Colour text;
        Canvas::Colour dim;
    };

    Look Of(int theme);
    Look Current();
    int Find(const std::string& name);
}
