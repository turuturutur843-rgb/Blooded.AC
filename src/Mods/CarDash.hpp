#pragma once

#include "CarModel.hpp"

#include <memory>

namespace BloodedVR {
    class CarDash {
    public:
        struct Look {
            Canvas::Colour accent{};
            float redline = 0.0f;
            bool gauge = true;
            bool yoke = false;

            bool operator==(const Look& other) const = default;
        };

        struct Reading {
            float angle = 0.0f;
            float slid = 0.0f;
            float rpm = 0.0f;
            CarShape::Dial dial;
        };

        CarDash();
        ~CarDash();
        void Show(const Look& look, const CarModel::Place& place, const Scene::Pose& wheel, const Reading& reading, double now);
        void Hide();

        static Scene::Pose Wheel(const Scene::Pose& seat, float far, float low, float radius);

    private:
        struct Parts;
        std::unique_ptr<Parts> parts;
    };
}
