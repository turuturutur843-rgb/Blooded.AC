#pragma once

#include "Canvas.hpp"

#include <string>

namespace BloodedVR::CarShape {
    struct Dial {
        int speed = 0;
        int gear = 0;
        bool miles = true;
        bool air = false;
        int height = 0;
        int pitch = 0;
        int bank = 0;
        int heading = 0;

        bool operator==(const Dial& other) const = default;
    };

    inline constexpr float kDialUp = 0.64f;
    inline constexpr float kDialBack = 0.5f;

    Canvas::Mesh Base(const Canvas::Colour& accent, float redline, bool gauge);
    Canvas::Mesh Readout(const Dial& dial, const Canvas::Colour& accent);
    Canvas::Mesh Needle();
    Canvas::Mesh Spokes(const Canvas::Colour& accent, bool yoke = false);
    Canvas::Mesh Ring(bool yoke = false);
    Canvas::Mesh Trim(const Canvas::Colour& accent, bool yoke = false);
    float NeedleTurn(float rpm, float redline);
}
