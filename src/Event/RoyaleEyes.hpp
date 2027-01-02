#pragma once

#include "Game.hpp"

namespace BloodedVR::Royale {
    class Eyes {
    public:
        Eyes();
        ~Eyes();
        Eyes(const Eyes&) = delete;
        Eyes& operator=(const Eyes&) = delete;

        void Keep();

    private:
        Game::Ref<::Camera> camera;
        float far = 0.0f;
        bool culling = true;
        float fog = 0.0f;
        Game::Color light;
        double next = 0.0;
    };
}
