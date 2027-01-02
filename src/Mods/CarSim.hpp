#pragma once

#include "EngineSound.hpp"
#include "Flight.hpp"

#include <cstdint>

namespace BloodedVR::CarSim {
    enum class Stage { Off, Key, Cranking, Running, Stopping };
    enum class Starting { Full, Quick, Silent };

    struct Pedals {
        float gas = 0.0f;
        float brake = 0.0f;
        float wheel = 0.0f;
        float pull = 0.0f;
        float gap = 0.0f;
        bool grounded = true;
        bool horn = false;
        bool neutral = false;
    };

    struct Setup {
        float topSpeed = 22.0f;
        float seconds = 5.0f;
        float steering = 1.0f;
        float grip = 1.0f;
        float idle = 0.0f;
        float redline = 0.0f;
        float drift = 0.0f;
        int speeds = 0;
        int kind = 0;
        Flight::Limits air;
        Starting starting = Starting::Full;
        EngineSound::Tune tune;
        EngineSound::Files files;
    };

    class Car {
    public:
        explicit Car(std::uint32_t seed = 7u) : dice(seed ? seed : 7u) {}

        void Start(const Setup& setup);
        void Stop();
        void Step(const Pedals& pedals, const Setup& setup, float seconds);
        void Bump(float actual);
        void Halt();
        void Land(float hard);

        Stage At() const { return stage; }
        bool Ready() const { return stage == Stage::Running && settled; }
        float Speed() const { return speed; }
        float Turning() const { return turning; }
        float Rpm() const { return rpm; }
        float Redline() const { return redline; }
        float Slip() const { return slip; }
        float Slide() const { return slide; }
        int Gear() const { return gear; }
        bool Shifting() const { return shiftLeft > 0.0f; }
        float Shake() const { return craft == Flight::Craft::None ? slip : wings.Stall() * (wings.Flying() ? 1.0f : 0.0f); }
        Flight::Craft Craft() const { return craft; }
        const Flight::Wings& Wings() const { return wings; }
        const EngineSound::State& Sound() const { return sound; }

    private:
        float Random();
        float Reach(int number) const;
        float WheelRpm() const;
        void Shift(int next, const EngineSound::Kind& kind);
        void Drive(const Pedals& pedals, const Setup& setup, const EngineSound::Kind& kind, float seconds);
        void Rev(const Pedals& pedals, const EngineSound::Kind& kind, float seconds);
        void Steer(const Pedals& pedals, const Setup& setup, float seconds);
        void Slide(const Pedals& pedals, const Setup& setup, float seconds);
        void Fly(const Pedals& pedals, const Setup& setup, float seconds);

        EngineSound::State sound;
        Flight::Wings wings;
        Flight::Craft craft = Flight::Craft::None;
        Stage stage = Stage::Off;
        std::uint32_t dice;
        bool settled = false;
        bool electric = false;
        float clock = 0.0f;
        float catchAt = 0.0f;
        float idle = 800.0f;
        float redline = 7000.0f;
        float topSpeed = 22.0f;
        int speeds = 6;
        float rpm = 0.0f;
        float throttle = 0.0f;
        float load = 0.0f;
        float boost = 0.0f;
        float speed = 0.0f;
        float turning = 0.0f;
        float curving = 0.0f;
        float slip = 0.0f;
        float slide = 0.0f;
        float flare = 0.0f;
        float cut = 0.0f;
        float shiftLeft = 0.0f;
        float shiftWait = 0.0f;
        float backing = 0.0f;
        float blip = 0.0f;
        int gear = 0;
        bool held = false;
    };
}
