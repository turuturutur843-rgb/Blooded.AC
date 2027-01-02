#pragma once

#include "CarCabin.hpp"
#include "CarShape.hpp"
#include "Scene.hpp"

#include <memory>

namespace BloodedVR {
    class CarModel {
    public:
        struct Design {
            int kind = -1;
            Canvas::Colour accent{};
            CarCabin::Fit fit;
            bool cabin = true;

            bool operator==(const Design& other) const = default;
        };

        struct Moves {
            float gas = 0.0f;
            float brake = 0.0f;
            float power = 0.0f;
            float spin = 0.0f;
            float steer = 0.0f;
            float speed = 0.0f;
            bool shifting = false;
            bool flying = false;
            CarShape::Dial dial;
        };

        struct Place {
            Scene::Pose seat;
            Scene::Vector3 eyes{0, 0, 0};
            bool outside = false;
        };

        CarModel();
        ~CarModel();
        void Show(const Design& design, const Place& place, const Moves& moves, double now, float seconds);
        void Hide();
        bool Ready() const;

        static void Put(Scene::Holder& holder, bool& outside, const Place& place, const Scene::Pose& pose);
        static float Floor(int kind, bool bodied, float height, float before);

    private:
        struct Parts;
        std::unique_ptr<Parts> parts;
    };
}
