#pragma once

#include "Game.hpp"

namespace BloodedVR {
    struct Orb {
        Game::Ref<::Component> object;
        Game::Ref<::Component> item;
        Game::Ref<::Rigidbody> body;
        int hue = -1;
        float size = -100.0f;
        double nextSize = 0.0;
        double nextAuthority = 0.0;
        double nextNoclip = 0.0;

        static bool Supported();
        bool Alive() const { return object.Get() && item.Get(); }
        bool Make(Game::Vector3 position);
        void Style(int wantedHue, float wantedSize);
        void Place(Game::Vector3 position);
        void Remove();
        void Forget();
    };
}
