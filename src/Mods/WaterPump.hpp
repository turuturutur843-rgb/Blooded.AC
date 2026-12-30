#pragma once

#include "Game.hpp"
#include "WaterPlan.hpp"

namespace BloodedVR::WaterPump {
    using WaterShapes::Drop;

    struct Landing {
        Game::Vector3 point;
        Game::Vector3 normal{0.0f, 1.0f, 0.0f};
        float time = WaterShapes::kLongest;
        bool hit = false;
    };

    struct Tap {
        float owed = 0.0f;

        int Take(float perSecond, float atOnce = 3.0f);
    };

    bool Supported();
    bool Ready();
    void Rest();
    int Layers();
    Landing Trace(const Drop& path, int layers = Layers());
    void Send(const Drop& drop);
    ::Material* Water();
    void Tick();
}
