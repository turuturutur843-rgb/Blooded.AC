#include "Flight.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Flight {
    namespace {
        constexpr float kRadians = 0.01745329f;
        constexpr float kPlaneShare = 0.75f;
        constexpr float kRotorShare = 0.6f;
        constexpr float kBurnerShare = 0.35f;
        constexpr float kSlowest = 0.32f;
        constexpr float kHill = 6.0f;
        constexpr float kSink = 7.0f;
        constexpr float kRise = 7.0f;
        constexpr float kLower = 5.0f;
        constexpr float kFlare = 2.2f;
        constexpr float kSoftest = 0.9f;
        constexpr float kTouch = 0.22f;
        constexpr float kEdge = 1.4f;
        constexpr float kDead = 0.1f;

        float Follow(float seconds, float time) { return 1.0f - std::exp(-seconds / time); }
        float Toward(float from, float to, float most) { return from + std::clamp(to - from, -most, most); }

        float Ease(float value) {
            value = std::clamp(value, 0.0f, 1.0f);
            return value * value * (3.0f - 2.0f * value);
        }

        float Past(float value) {
            const float amount = std::clamp((std::fabs(value) - kDead) / (1.0f - kDead), 0.0f, 1.0f);
            return std::copysign(amount, value);
        }
    }

    void Wings::Reset() { *this = Wings{}; }

    void Wings::Touch(float gap) {
        climb = std::max(climb, -(kSoftest + std::max(gap, 0.0f) * kFlare));
        if (gap > kTouch || climb > 0.3f || since < 0.7f) return;
        flying = false;
        since = 0.0f;
        climb = sink = 0.0f;
    }

    void Wings::Taxi(const Controls& controls, float top, float slowest, float seconds) {
        pitch += (0.0f - pitch) * Follow(seconds, 0.15f);
        bank += (0.0f - bank) * Follow(seconds, 0.15f);
        climb = sink = stall = 0.0f;
        const bool idle = power < 0.02f;
        const float share = speed / top;
        speed += top * 0.55f * (power - share * std::fabs(share)) * seconds;
        if (controls.brake > 0.05f && speed > 0.0f) speed = Toward(speed, 0.0f, controls.brake * 12.0f * seconds);
        else if (idle && controls.brake <= 0.05f) speed = Toward(speed, 0.0f, 2.0f * seconds);
        backing = idle && controls.brake > 0.15f && speed < 0.25f ? backing + seconds : 0.0f;
        if (backing > 0.3f) speed = Toward(speed, -2.5f, 5.0f * seconds);
        const float wanted = controls.wheel * 80.0f * std::clamp(speed / 3.0f, -1.0f, 1.0f);
        turning += (wanted - turning) * Follow(seconds, 0.1f);
        ahead = speed;
        const bool lifts = speed > slowest && controls.pull > 0.15f && power > 0.4f && since > 0.6f;
        if (!lifts && controls.gap < kEdge) return;
        flying = true;
        since = 0.0f;
        climb = lifts ? 1.5f : 0.0f;
    }

    void Wings::Glide(const Controls& controls, const Limits& limits, bool jet, float top, float slowest, float seconds) {
        const float lift = Ease((speed - 0.65f * slowest) / (0.35f * slowest));
        const float steepest = jet ? 55.0f : 38.0f;
        const float nose = Past(controls.pull) * steepest * lift - 25.0f * (1.0f - lift);
        pitch += std::clamp((nose - pitch) * Follow(seconds, 0.22f), -110.0f * seconds, 110.0f * seconds);
        const float rising = std::sin(pitch * kRadians);
        const float share = speed / top;
        speed += (top * (jet ? 0.65f : 0.55f) * (power - share * std::fabs(share)) - kHill * rising) * seconds;
        speed = std::clamp(speed, 0.0f, top * 1.35f);
        sink += ((1.0f - lift) * kSink - sink) * Follow(seconds, 0.45f);
        stall = 1.0f - lift;
        ahead = speed * std::cos(pitch * kRadians);
        climb += (speed * rising - sink - climb) * Follow(seconds, 0.08f);
        const float wanted = Past(controls.wheel);
        bank += (wanted * (jet ? 70.0f : 50.0f) - bank) * Follow(seconds, 0.2f);
        turning = bank / (jet ? 70.0f : 50.0f) * (jet ? 85.0f : 70.0f) * limits.turning * (0.35f + 0.65f * lift);
        Touch(controls.gap);
    }

    void Wings::Wing(Craft craft, const Controls& controls, const Limits& limits, float seconds) {
        const bool jet = craft == Craft::Jet;
        power = std::clamp(power + (controls.gas / 1.1f - controls.brake / 0.9f) * seconds, 0.0f, 1.0f);
        burner += ((jet && controls.gas > 0.85f && power > 0.99f ? 1.0f : 0.0f) - burner) * Follow(seconds, 0.25f);
        const float usual = limits.speed * (jet ? 1.0f : kPlaneShare);
        const float top = usual * (1.0f + kBurnerShare * burner);
        const float slowest = usual * kSlowest;
        if (flying) Glide(controls, limits, jet, top, slowest, seconds);
        else Taxi(controls, top, slowest, seconds);
    }

    void Wings::Rotor(const Controls& controls, const Limits& limits, float seconds) {
        const float top = limits.speed * kRotorShare;
        const float lever = controls.gas - controls.brake;
        const float effort = 0.55f + 0.45f * std::max(controls.gas, std::fabs(speed) / top * 0.6f) - 0.2f * controls.brake;
        power += ((flying ? effort : 0.3f + 0.6f * controls.gas) - power) * Follow(seconds, 0.25f);
        if (!flying) {
            speed = Toward(speed, 0.0f, 8.0f * seconds);
            turning += (0.0f - turning) * Follow(seconds, 0.1f);
            pitch += (0.0f - pitch) * Follow(seconds, 0.15f);
            bank += (0.0f - bank) * Follow(seconds, 0.15f);
            ahead = speed;
            climb = 0.0f;
            if ((controls.gas < 0.1f || since < 0.3f) && controls.gap < kEdge) return;
            flying = true;
            since = 0.0f;
        }
        const float push = -Past(controls.pull);
        const float wanted = push * top * (push > 0.0f ? 1.0f : 0.45f);
        speed += (wanted - speed) * Follow(seconds, 0.8f);
        if (std::fabs(speed) < 0.05f && push == 0.0f) speed = 0.0f;
        ahead = speed;
        climb += (lever * (lever > 0.0f ? kRise : kLower) - climb) * Follow(seconds, 0.3f);
        pitch += (-(wanted - speed * 0.5f) / top * 22.0f - pitch) * Follow(seconds, 0.3f);
        const float turn = Past(controls.wheel);
        turning += (turn * 95.0f * limits.turning - turning) * Follow(seconds, 0.2f);
        bank += (turn * 35.0f * std::clamp(speed / top, -1.0f, 1.0f) - bank) * Follow(seconds, 0.25f);
        Touch(controls.gap);
    }

    void Wings::Step(Craft craft, const Controls& controls, const Limits& limits, float seconds) {
        seconds = std::clamp(seconds, 0.0f, 0.1f);
        since += seconds;
        if (craft == Craft::Helicopter) Rotor(controls, limits, seconds);
        else if (craft != Craft::None) Wing(craft, controls, limits, seconds);
    }
}
