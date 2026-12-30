#pragma once

#include "EngineSound.hpp"
#include "SoundParts.hpp"

#include <array>

namespace BloodedVR::EngineSound {
    class Starter {
    public:
        Starter();
        void Block(const State& state, const Kind& kind);
        float Run(float rpm, float phase, SoundParts::Dice& dice);

    private:
        const Kind* kind = nullptr;
        float wish = 0.0f;
        float pumpWish = 0.0f;
        float level = 0.0f;
        float pump = 0.0f;
        float motor = 0.0f;
        SoundParts::Turner mesh;
        SoundParts::Turner humming;
        SoundParts::Low flutter;
        SoundParts::Band low;
        SoundParts::Band high;
        float rise = 0.0f;
        float fall = 0.0f;
        float follow = 0.0f;
        float coast = 0.0f;
    };

    class Blower {
    public:
        Blower();
        void Block(float amount, float boost, bool closed, bool flutters, SoundParts::Dice& dice);
        float Run(SoundParts::Dice& dice);

    private:
        float amount = 0.0f;
        float boost = 0.0f;
        bool flutters = false;
        bool shut = true;
        float dumpTime = 0.0f;
        float beat = 1.0f;
        float hertz = 0.0f;
        SoundParts::Fade dump;
        SoundParts::Turner whistle;
        SoundParts::Low wander;
        SoundParts::Band air;
    };

    class Rubber {
    public:
        Rubber();
        float Run(float speed, float slip, SoundParts::Dice& dice);

    private:
        SoundParts::Low road;
        SoundParts::Low wind;
        SoundParts::Band roar;
        SoundParts::Low slow;
        SoundParts::Low quick;
        std::array<SoundParts::Turner, 2> squeals;
        SoundParts::Band squeal;
    };

    class Hooter {
    public:
        Hooter();
        void Block(const State& state, const Kind& kind);
        float Run();

    private:
        Horn type = Horn::Car;
        Clip own;
        bool pressed = false;
        float level = 0.0f;
        float time = 0.0f;
        double at = 0.0;
        std::array<SoundParts::Turner, 3> notes;
        std::array<SoundParts::Band, 2> bell;
        SoundParts::Turner beep;
        bool beeping = false;
        float beepTime = 0.0f;
        float beepLevel = 0.0f;
    };

    class Clunks {
    public:
        Clunks();
        void Thud(float strength, float seconds);
        void Strike(float strength);
        void Crash(float strength);
        void Land(float strength);
        void Crack(float strength, float seconds);
        void Shudder();
        void Tink(SoundParts::Dice& dice);
        void Block();
        float Run(SoundParts::Dice& dice);

    private:
        SoundParts::Fade thud;
        SoundParts::Fade scrape;
        SoundParts::Fade crack;
        SoundParts::Low rumble;
        SoundParts::Band scraping;
        SoundParts::Band cracking;
        std::array<SoundParts::Ring, 3> body;
        std::array<SoundParts::Ring, 3> metal;
        float struck = 0.0f;
        float shudder = 0.0f;
        float shudderTime = 0.0f;
        float shudderKeep = 0.0f;
    };

    class Recording {
    public:
        void Start(const Files& files);
        void Stop(const Files& files);
        float Run(const State& state, float rpm, float revs, float load);
        bool Busy() const { return startAt >= 0.0 || stopAt >= 0.0; }

    private:
        double idleAt = 0.0;
        double driveAt = 0.0;
        double startAt = -1.0;
        double stopAt = -1.0;
        float level = 0.0f;
    };
}
