#pragma once

#include "Core.hpp"
#include "Motion.hpp"
#include "Prop.hpp"
#include "SpawnPace.hpp"
#include "Weapons.hpp"

#include <cmath>
#include <string>
#include <vector>

namespace BloodedVR::Cast {
    inline const std::vector<std::string> kTriggerMods = {
            "Web Shooters", "Up & Down", "Car Mode", "Play Theremin", "Play Ukulele", "Red And Blue",
            "Water Stream", "Giant Water Ball", "Rasengan", "Rasenshuriken", "Chidori", "Fireball Jutsu",
    };

    inline bool Free(bool left) { return !Game::Grip(left) && !(Weapons::CanSeeHeldItems() && Weapons::HeldItem(left)); }

    inline float BodyScale() {
        const float scale = Game::player->Scale();
        return std::isfinite(scale) ? std::clamp(scale, 0.3f, 3.0f) : 1.0f;
    }

    struct Hold {
        bool on = false;
        double since = 0.0;

        float Time() const { return static_cast<float>(Runtime::Now() - since); }

        bool Start() {
            if (on || !Game::input.Pressed(&Game::Buttons::rightTrigger) || !Free(false)) return false;
            on = true;
            since = Runtime::Now();
            return true;
        }

        bool Stop() {
            if (!on || Game::input.now.rightTrigger) return false;
            on = false;
            return true;
        }
    };

    struct Swing {
        Game::Vector3 speed;

        void Step(Game::Vector3 position) {
            constexpr double kShortest = 0.03;
            constexpr double kLongest = 0.3;
            const double now = Runtime::Now();
            const double passed = now - time;
            if (passed < kShortest) return;
            speed = passed < kLongest ? (position - before) / static_cast<float>(passed) : Game::Vector3(0.0f, 0.0f, 0.0f);
            before = position;
            time = now;
        }

    private:
        Game::Vector3 before;
        double time = 0.0;
    };

    struct Summon {
        Prop prop;
        int tries = 0;
        double last = 0.0;

        bool Have(const char* id, Game::Vector3 position, int hue, int strength, float scale) {
            constexpr int kMostTries = 3;
            constexpr double kGap = 0.3;
            constexpr double kForget = 20.0;
            if (prop.Alive()) return true;
            const double now = Runtime::Now();
            if (now - last > kForget) tries = 0;
            if (tries >= kMostTries || now - last < kGap || !SpawnPace::Ready()) return false;
            ++tries;
            last = now;
            return prop.Make(id, position, hue, strength, Prop::SizeFor(scale));
        }

        void Remove() {
            prop.Remove();
            tries = 0;
            last = 0.0;
        }
    };
}
