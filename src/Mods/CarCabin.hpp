#pragma once

#include "CarShape.hpp"

#include <array>

namespace BloodedVR::CarCabin {
    struct Fit {
        float far = 0.4f;
        float low = 0.32f;
        float floor = 0.92f;
        bool bodied = false;

        bool operator==(const Fit& other) const = default;
    };

    struct Part {
        Canvas::Mesh mesh;
        std::array<float, 3> at{};
    };

    struct Inside {
        Canvas::Mesh body;
        Canvas::Mesh marks;
        Canvas::Mesh glass;
        Canvas::Mesh guard;
        Part stick;
        Part gas;
        Part brake;
        Canvas::Mesh blades;
        Canvas::Mesh haze;
        std::array<float, 3> hub{};
        bool upright = false;
        bool screen = false;
    };

    Inside Build(int kind, const Canvas::Colour& accent, const Fit& fit);
    Canvas::Mesh Screen(const CarShape::Dial& dial, int power, const Canvas::Colour& accent, const Fit& fit);
    std::array<float, 2> Lever(int kind, int gear);
}
