#pragma once

#include <array>

namespace BloodedVR::CarWheel {
    struct Hand {
        float right = 0.0f;
        float up = 0.0f;
        float out = 0.0f;
        bool grip = false;
    };

    struct Pulse {
        float strength = 0.0f;
        float seconds = 0.0f;
    };

    inline constexpr float kTravel = 0.12f;
    inline constexpr float kRadius = 0.17f;

    struct Rim {
        float radius = 0.17f;
        float lock = 150.0f;
    };

    class Steering {
    public:
        void Step(const std::array<Hand, 2>& hands, const Rim& rim, float speed, float seconds);
        void LetGo();
        void Reset();

        float Angle() const { return angle; }
        float Share() const { return share; }
        float Pull() const { return pull; }
        bool Held(int side) const { return holds[side].held; }
        bool Held() const { return Held(0) || Held(1); }
        bool Horn() const { return honking[0] || honking[1]; }
        const Pulse& Feel(int side) const { return pulses[side]; }

    private:
        struct Hold {
            bool held = false;
            bool grip = true;
            float wait = 0.0f;
            float last = 0.0f;
            float from = 0.0f;
        };

        void Grab(int side, const Hand& hand, const Rim& rim, float seconds);
        void Turn(const std::array<Hand, 2>& hands, const Rim& rim);
        void Push(const std::array<Hand, 2>& hands);
        void Centre(float speed, float seconds);
        void Honk(int side, const Hand& hand, const Rim& rim);

        std::array<Hold, 2> holds;
        std::array<Pulse, 2> pulses;
        std::array<bool, 2> honking{};
        float angle = 0.0f;
        float share = 0.0f;
        float pull = 0.0f;
        bool stopped = false;
    };
}
