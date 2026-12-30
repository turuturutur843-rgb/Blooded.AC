#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace BloodedVR::SoundParts {
    inline constexpr int kRate = 48000;
    inline constexpr float kStep = 1.0f / static_cast<float>(kRate);

    inline float Mix(float from, float to, float amount) { return from + (to - from) * amount; }

    inline float Ease(float amount) {
        amount = std::clamp(amount, 0.0f, 1.0f);
        return amount * amount * (3.0f - 2.0f * amount);
    }

    inline float Hump(float amount) { return amount <= 0.0f || amount >= 1.0f ? 0.0f : 4.0f * amount * (1.0f - amount); }

    inline float Sine(float turns) {
        const float x = turns - std::floor(turns + 0.5f);
        const float curve = 8.0f * x * (1.0f - 2.0f * std::fabs(x));
        return curve * (0.775f + 0.225f * std::fabs(curve));
    }

    inline float Soft(float value) {
        value = std::clamp(value, -3.0f, 3.0f);
        return value * (27.0f + value * value) / (27.0f + 9.0f * value * value);
    }

    inline float Keep(float seconds) { return std::exp(-kStep / std::max(seconds, 0.00001f)); }
    inline float Rate(float seconds) { return 1.0f - Keep(seconds); }
    inline float Cut(float hertz) { return 1.0f - std::exp(-6.28318531f * hertz * kStep); }

    struct Dice {
        std::uint32_t state = 1;

        std::uint32_t Roll() {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        }

        float Unit() { return static_cast<float>(Roll() >> 8) / 16777216.0f; }
        float White() { return Unit() * 2.0f - 1.0f; }
        float Bell() { return White() + White() + White(); }
    };

    struct Low {
        float at = 0.0f;

        float Run(float value, float amount) {
            at += (value - at) * amount;
            return at;
        }
    };

    struct Turner {
        float at = 0.0f;

        float Run(float hertz) {
            at += hertz * kStep;
            at -= std::floor(at);
            return at;
        }
    };

    struct Band {
        float gain = 0.0f;
        float near = 0.0f;
        float far = 0.0f;
        float in1 = 0.0f;
        float in2 = 0.0f;
        float out1 = 0.0f;
        float out2 = 0.0f;

        void Set(float hertz, float sharpness) {
            const float angle = 6.28318531f * std::clamp(hertz, 20.0f, 20000.0f) * kStep;
            const float width = std::sin(angle) / (2.0f * sharpness);
            gain = width / (1.0f + width);
            near = 2.0f * std::cos(angle) / (1.0f + width);
            far = -(1.0f - width) / (1.0f + width);
        }

        float Run(float value) {
            const float out = gain * (value - in2) + near * out1 + far * out2;
            in2 = in1;
            in1 = value;
            out2 = out1;
            out1 = out;
            return out;
        }

        void Settle() {
            if (std::fabs(out1) + std::fabs(out2) < 1.0e-12f) out1 = out2 = 0.0f;
        }
    };

    struct Ring {
        float near = 0.0f;
        float far = 0.0f;
        float gain = 0.0f;
        float out1 = 0.0f;
        float out2 = 0.0f;

        void Set(float hertz, float seconds, float level) {
            const float angle = 6.28318531f * hertz * kStep;
            const float keep = Keep(seconds);
            near = 2.0f * keep * std::cos(angle);
            far = -keep * keep;
            gain = level * std::sin(angle);
        }

        float Run(float value) {
            const float out = gain * value + near * out1 + far * out2;
            out2 = out1;
            out1 = out;
            return out;
        }

        void Settle() {
            if (std::fabs(out1) + std::fabs(out2) < 1.0e-12f) out1 = out2 = 0.0f;
        }
    };

    struct Fade {
        float level = 0.0f;
        float keep = 0.0f;

        void Fire(float amount, float seconds) {
            level = std::max(level, amount);
            keep = Keep(seconds);
        }

        float Run() {
            const float now = level;
            level = level < 0.000001f ? 0.0f : level * keep;
            return now;
        }
    };

    template <int Size>
    struct Tube {
        std::array<float, Size> data{};
        int at = 0;

        void Put(float value) {
            data[at] = value;
            at = (at + 1) & (Size - 1);
        }

        float Get(int back) const { return data[(at - back) & (Size - 1)]; }

        float Between(float back) const {
            const int whole = static_cast<int>(back);
            return Mix(Get(whole), Get(whole + 1), back - static_cast<float>(whole));
        }
    };
}
