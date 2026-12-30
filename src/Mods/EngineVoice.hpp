#pragma once

#include "EngineSound.hpp"

#include <cstdint>

namespace BloodedVR::EngineVoice {
    void Set(const EngineSound::State& state, float others, double now);
    void Stop();
    bool Quiet();
    bool Sending();
    bool Heard();
    void Gate(float open, float close, float hold);
    bool Play(float* out, int frames, int channels, int rate, double now);
    void Send(int path, float* data, int frames, int channels, int rate);
    void Send(int path, std::int16_t* data, int frames, int channels, int rate);
}
