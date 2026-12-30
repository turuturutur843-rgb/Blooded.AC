#pragma once

#include "Game.hpp"

#include <string>

namespace BloodedVR {
    struct Prop {
        Game::Ref<::Component> object;
        Game::Ref<::Component> item;
        Game::Ref<::Rigidbody> body;
        float size = 0.0f;
        double nextCheck = 0.0;
        double nextClaim = 0.0;
        double nextSize = 0.0;
        bool mine = false;

        bool Make(const std::string& id, Game::Vector3 position, int hue, int strength, float wantedSize);
        bool Take(::Component* spawned);
        bool Alive() const { return object.Get() != nullptr; }
        bool Is(::Component* other) const { return other && item.Get() == other; }
        bool Move(Game::Vector3 position, Game::Quaternion rotation);
        void Resize(float wantedSize);
        void Remove();

        static bool Supported();
        static float SizeFor(float scale) { return scale >= 1.0f ? (scale - 1.0f) / 1.5f : (scale - 1.0f) / 0.8f; }
        static void Discard(::Component* spawned);
        static void Tick();
    };
}
