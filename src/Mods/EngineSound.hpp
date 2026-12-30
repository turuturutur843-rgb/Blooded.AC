#pragma once

#include "Flight.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace BloodedVR::EngineSound {
    inline constexpr int kBlock = 32;
    inline constexpr int kMostCylinders = 12;
    inline constexpr int kCars = 10;

    enum class Muffler { Straight, Sport, Stock, Quiet };
    enum class Turbo { Own, Off, Whistle, Flutter };
    enum class Horn { Car, Truck, Ahooga, Musical };

    struct Kind {
        const char* name = "";
        const char* about = "";
        int cylinders = 4;
        std::array<float, kMostCylinders> fire{};
        std::array<int, kMostCylinders> bank{};
        float idle = 800.0f;
        float redline = 7000.0f;
        float runner = 0.45f;
        float spread = 0.04f;
        float pipe = 3.0f;
        float uneven = 0.2f;
        float other = 1.0f;
        float tail = 0.5f;
        float mouth = 0.03f;
        float muffler = 6.0f;
        float knock = 0.1f;
        float valves = 0.3f;
        float intake = 0.5f;
        float airbox = 120.0f;
        float turbo = 0.0f;
        bool flutters = false;
        float rough = 1.0f;
        float gears = 0.1f;
        float crank = 230.0f;
        float teeth = 130.0f;
        float catches = 0.8f;
        float response = 1.0f;
        float shift = 0.25f;
        int speeds = 6;
        bool beeps = false;
        Flight::Craft craft = Flight::Craft::None;

        bool Turbine() const { return craft == Flight::Craft::Jet || craft == Flight::Craft::Helicopter; }
    };

    struct Tune {
        float volume = 1.0f;
        float pitch = 1.0f;
        float exhaust = 1.0f;
        float intake = 1.0f;
        float rattle = 1.0f;
        float pops = 1.0f;
        float rough = 1.0f;
        float tyres = 1.0f;
        Muffler muffler = Muffler::Stock;
        Turbo turbo = Turbo::Own;
        Horn horn = Horn::Car;
    };

    using Clip = std::shared_ptr<const std::vector<float>>;

    struct Files {
        Clip start;
        Clip idle;
        Clip drive;
        Clip stop;
        Clip horn;
        float driveRpm = 3000.0f;
        bool Loops() const { return idle || drive; }
    };

    struct State {
        int kind = 0;
        float idle = 800.0f;
        float redline = 7000.0f;
        float rpm = 0.0f;
        float throttle = 0.0f;
        float load = 0.0f;
        float fire = 0.0f;
        float starter = 0.0f;
        float pump = 0.0f;
        float boost = 0.0f;
        float speed = 0.0f;
        float slip = 0.0f;
        float crash = 0.0f;
        float landing = 0.0f;
        bool horn = false;
        bool reverse = false;
        unsigned clicks = 0;
        unsigned starts = 0;
        unsigned stops = 0;
        unsigned shifts = 0;
        unsigned crashes = 0;
        unsigned landings = 0;
        Tune tune;
        Files files;
    };

    const std::vector<Kind>& Kinds();
    float Seconds(const Clip& clip);

    class Synth {
    public:
        explicit Synth(std::uint32_t seed);
        ~Synth();
        void Render(const State& state, float* left, float* right, int frames);
        bool Quiet() const;

    private:
        struct Parts;
        std::unique_ptr<Parts> parts;
    };
}
