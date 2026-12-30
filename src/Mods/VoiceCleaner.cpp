#include "VoiceCleaner.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace BloodedVR {
    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr float kFar = std::numeric_limits<float>::max();
        constexpr float kLearnTime = 3.2f;
        constexpr float kBias = 2.1f;
        constexpr float kNoisiest = 0.035f;
        constexpr float kSmoothTime = 0.033f;
        constexpr float kMuted = 0.5f;
        constexpr float kPastTime = 0.175f;
        constexpr float kSpeech = 3.2f;
        constexpr float kQuietest = 0.0009f;
        constexpr float kHoldTime = 0.25f;
        constexpr float kRest = 0.25f;
        constexpr float kTarget = 0.13f;
        constexpr float kFaintest = 0.004f;
        constexpr float kLeastNoise = 1.0e-9f;
        constexpr float kNothing = 1.0e-6f;
        constexpr float kLeast = 0.35f;
        constexpr float kMost = 7.0f;
        constexpr float kCeiling = 0.89f;

        float Ramp(float from, float to, float value) {
            const float share = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
            return share * share * (3.0f - 2.0f * share);
        }

        float Follow(float seconds, float time) { return 1.0f - std::exp(-seconds / time); }

        float Tone(float hertz) {
            const auto bell = [hertz](float centre, float octaves) {
                const float away = std::log2(std::max(hertz, 1.0f) / centre) / octaves;
                return std::exp(-away * away);
            };
            const float decibels = -2.0f * bell(320.0f, 0.7f) + 3.0f * bell(3800.0f, 0.9f) + 1.5f * Ramp(6000.0f, 11000.0f, hertz);
            return Ramp(55.0f, 115.0f, hertz) * std::pow(10.0f, decibels / 20.0f);
        }
    }

    VoiceCleaner::VoiceCleaner(int rate) : rate(rate), size(256) {
        while (size < rate / 50) size *= 2;
        hop = size / 4;
        bins = size / 2 + 1;
        scale = 2.0f / (static_cast<float>(size) * static_cast<float>(size) * 0.375f);
        step = static_cast<float>(hop) / static_cast<float>(rate);
        settle = Follow(step, kSmoothTime);
        fresh = Follow(step, kPastTime);
        partFrames = std::max(static_cast<int>(kLearnTime / static_cast<float>(kParts) / step), 1);
        follow = Follow(1.0f / static_cast<float>(rate), 0.12f);
        relax = std::exp(-1.0f / (0.08f * static_cast<float>(rate)));
        input.assign(size, 0.0f);
        output.assign(size, 0.0f);
        window.resize(size);
        order.resize(size);
        turns.resize(size / 2);
        work.resize(size);
        for (int i = 0; i < size; ++i) window[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(i) / static_cast<float>(size));
        for (int i = 0; i < size / 2; ++i) turns[i] = std::polar(1.0f, -2.0f * kPi * static_cast<float>(i) / static_cast<float>(size));
        for (int i = 1; i < size; ++i) order[i] = order[i / 2] / 2 + (i % 2) * size / 2;
        for (std::vector<float>* list : {&power, &smooth, &before}) list->assign(bins, 0.0f);
        noise.assign(bins, kLeastNoise);
        for (std::vector<float>& list : lowest) list.assign(bins, kFar);
        past.assign(bins, kFar);
        keep.assign(bins, 1.0f);
        tone.resize(bins);
        for (int i = 0; i < bins; ++i) tone[i] = Tone(static_cast<float>(i) * static_cast<float>(rate) / static_cast<float>(size));
    }

    void VoiceCleaner::Transform() {
        for (int i = 0; i < size; ++i) if (i < order[i]) std::swap(work[i], work[order[i]]);
        for (int half = 1; half < size; half *= 2) {
            const int stride = size / (half * 2);
            for (int start = 0; start < size; start += half * 2) {
                for (int i = 0; i < half; ++i) {
                    const std::complex<float> turn = turns[i * stride];
                    const std::complex<float> far = work[start + half + i];
                    const std::complex<float> moved{far.real() * turn.real() - far.imag() * turn.imag(), far.real() * turn.imag() + far.imag() * turn.real()};
                    work[start + half + i] = work[start + i] - moved;
                    work[start + i] += moved;
                }
            }
        }
    }

    void VoiceCleaner::Learn() {
        if (++frames % partFrames == 0) {
            part = (part + 1) % kParts;
            std::fill(lowest[part].begin(), lowest[part].end(), kFar);
            std::fill(past.begin(), past.end(), kFar);
            for (const std::vector<float>& list : lowest) {
                for (int i = 0; i < bins; ++i) past[i] = std::min(past[i], list[i]);
            }
        }
        float all = 0.0f;
        for (int i = 0; i < bins; ++i) {
            lowest[part][i] = std::min(lowest[part][i], smooth[i]);
            noise[i] = std::min(lowest[part][i], past[i]) * kBias;
            all += noise[i];
        }
        const float share = std::min(kNoisiest * kNoisiest / std::max(all * scale, 1.0e-12f), 1.0f);
        for (float& value : noise) value = value * share + kLeastNoise;
    }

    void VoiceCleaner::Remember(bool sound) {
        silent = sound ? 0.0f : silent + step;
        if (silent > kMuted) {
            heard = 0;
            return;
        }
        if (heard < size / hop) {
            if (!sound || ++heard < size / hop) return;
            smooth = power;
            std::fill(past.begin(), past.end(), kFar);
            for (std::vector<float>& list : lowest) std::fill(list.begin(), list.end(), kFar);
        }
        Learn();
    }

    void VoiceCleaner::Listen() {
        const float width = static_cast<float>(rate) / static_cast<float>(size);
        const int from = static_cast<int>(180.0f / width) + 1;
        const int to = std::min(static_cast<int>(4200.0f / width), bins - 1);
        float voice = 0.0f;
        float behind = 0.0f;
        for (int i = from; i <= to; ++i) {
            voice += smooth[i];
            behind += noise[i];
        }
        const bool known = heard >= size / hop;
        if (known && voice > behind * kSpeech && voice * scale > kQuietest * kQuietest) hold = kHoldTime;
        else hold = std::max(hold - step, 0.0f);
        const float now = !known || hold > 0.0f ? 1.0f : 0.0f;
        speaking += (now - speaking) * Follow(step, now > speaking ? 0.006f : 0.09f);
    }

    void VoiceCleaner::Level(const Tune& tune) {
        float sum = 0.0f;
        for (int i = 0; i < bins; ++i) sum += power[i] * keep[i] * keep[i];
        const float now = std::sqrt(sum * scale);
        if (!tune.level) {
            wanted = 1.0f;
            return;
        }
        if (hold < kHoldTime || now < std::max(loud * 0.12f, kFaintest)) return;
        loud += (now - loud) * Follow(step, loud <= 0.0f ? 0.0001f : now > loud ? 0.15f : 2.5f);
        wanted = std::clamp(kTarget / std::max(loud, 0.0001f), kLeast, kMost);
    }

    void VoiceCleaner::Frame(const Tune& tune) {
        for (int i = 0; i < size; ++i) work[i] = {input[(at + i) % size] * window[i], 0.0f};
        Transform();
        float all = 0.0f;
        for (int i = 0; i < bins; ++i) {
            power[i] = std::norm(work[i]);
            smooth[i] += (power[i] - smooth[i]) * settle;
            all += power[i];
        }
        Remember(std::sqrt(all * scale) > kNothing);
        Listen();
        const float rest = kRest + (1.0f - kRest) * speaking;
        for (int i = 0; i < bins; ++i) {
            const float over = power[i] / (noise[i] * tune.strength);
            const float ahead = (1.0f - fresh) * before[i] + fresh * std::max(over - 1.0f, 0.0f);
            const float share = std::max(ahead / (1.0f + ahead), tune.floor);
            before[i] = share * share * over;
            keep[i] = share * rest * tone[i];
        }
        Level(tune);
        const float whole = 1.0f / (1.5f * static_cast<float>(size));
        for (int i = 0; i < bins; ++i) {
            const float left = keep[std::max(i - 1, 0)];
            const float right = keep[std::min(i + 1, bins - 1)];
            const std::complex<float> value = work[i] * ((left + right) * 0.25f + keep[i] * 0.5f) * whole;
            work[i] = std::conj(value);
            if (i > 0 && i < size / 2) work[size - i] = value;
        }
        Transform();
        for (int i = 0; i < size; ++i) output[(at + i) % size] += work[i].real() * window[i];
    }

    float VoiceCleaner::Run(float value, const Tune& tune) {
        input[at] = std::isfinite(value) ? std::clamp(value, -1.0f, 1.0f) : 0.0f;
        float cleaned = std::exchange(output[at], 0.0f);
        at = (at + 1) % size;
        if (at % hop == 0) Frame(tune);
        gain += (wanted - gain) * follow;
        cleaned *= gain;
        peak = std::max(std::fabs(cleaned), peak * relax);
        return peak > kCeiling ? cleaned * kCeiling / peak : cleaned;
    }
}
