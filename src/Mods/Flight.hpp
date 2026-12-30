#pragma once

namespace BloodedVR::Flight {
    enum class Craft { None, Plane, Jet, Helicopter };

    struct Controls {
        float gas = 0.0f;
        float brake = 0.0f;
        float wheel = 0.0f;
        float pull = 0.0f;
        float gap = 0.0f;
    };

    struct Limits {
        float speed = 26.8f;
        float turning = 1.0f;
    };

    class Wings {
    public:
        void Reset();
        void Bump(float actual) { speed = speed < 0.0f ? -actual : actual; }
        void Step(Craft craft, const Controls& controls, const Limits& limits, float seconds);

        bool Flying() const { return flying; }
        float Speed() const { return speed; }
        float Ahead() const { return ahead; }
        float Climb() const { return climb; }
        float Turning() const { return turning; }
        float Pitch() const { return pitch; }
        float Bank() const { return bank; }
        float Power() const { return power; }
        float Burner() const { return burner; }
        float Stall() const { return stall; }

    private:
        void Wing(Craft craft, const Controls& controls, const Limits& limits, float seconds);
        void Rotor(const Controls& controls, const Limits& limits, float seconds);
        void Taxi(const Controls& controls, float top, float slowest, float seconds);
        void Glide(const Controls& controls, const Limits& limits, bool jet, float top, float slowest, float seconds);
        void Touch(float gap);

        bool flying = false;
        float speed = 0.0f;
        float ahead = 0.0f;
        float climb = 0.0f;
        float sink = 0.0f;
        float turning = 0.0f;
        float pitch = 0.0f;
        float bank = 0.0f;
        float power = 0.0f;
        float burner = 0.0f;
        float stall = 0.0f;
        float since = 10.0f;
        float backing = 0.0f;
    };
}
