#pragma once

#include "Scene.hpp"

#include <memory>
#include <string>

namespace BloodedVR {
    class Countdown {
    public:
        static constexpr double kShortest = 1.0;
        static constexpr double kStay = 0.8;

        Countdown(const std::string& title, double left) : title(title), total(left) {}

        void Draw(double left, Scene::Vector3 head, Scene::Vector3 forward, float seconds);

    private:
        struct View;

        void Paint(View& view, double left) const;

        std::string title;
        double total;
        int second = 0;
        float pop = 0.0f;
        Scene::Vector3 ahead{0.0f, 0.0f, 1.0f};
        std::shared_ptr<View> view;
    };
}
