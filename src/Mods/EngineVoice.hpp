#pragma once

#include "EngineSound.hpp"

#include <cstdint>

namespace BloodedVR::EngineVoice {
    struct Ear {
        float left = 1.0f;
        float right = 1.0f;
    };

    Ear From(float right, float distance, float volume = 1.0f);
    void Other(std::uint32_t id, const EngineSound::State& state, double now, Ear ear);
    void Leave(std::uint32_t id);
    void Set(const EngineSound::State& state, float others, double now);
    void Set(const EngineSound::State& state, float others, double now, Ear ear);
    void Stop();
    bool Quiet();
    bool Sending();
    bool Heard();
    void Gate(float open, float close, float hold);
    bool Play(float* out, int frames, int channels, int rate, double now);
    void Send(int path, float* data, int frames, int channels, int rate);
    void Send(int path, std::int16_t* data, int frames, int channels, int rate);
}
