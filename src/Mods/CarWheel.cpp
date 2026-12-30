#include "CarWheel.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::CarWheel {
    namespace {
        constexpr float kDegrees = 180.0f / 3.14159265f;
        constexpr float kGrabTime = 0.3f;
        constexpr float kReach = 0.1f;
        constexpr float kInner = 0.45f;
        constexpr float kSteady = 0.3f;
        constexpr float kHorn = 0.36f;
        constexpr float kHornFront = 0.045f;
        constexpr float kHornBack = 0.09f;
        constexpr float kFastest = 720.0f;

        float Around(const Hand& hand) { return std::atan2(hand.right, hand.up) * kDegrees; }
        float Away(const Hand& hand) { return std::hypot(hand.right, hand.up); }
    }

    void Steering::Grab(int side, const Hand& hand, const Rim& rim, float seconds) {
        Hold& hold = holds[side];
        hold.wait = hand.grip && !hold.grip ? kGrabTime : std::max(hold.wait - seconds, 0.0f);
        hold.grip = hand.grip;
        if (!hand.grip) {
            if (hold.held) pulses[side] = {0.15f, 0.02f};
            hold.held = false;
            hold.wait = 0.0f;
            return;
        }
        if (hold.held || hold.wait <= 0.0f) return;
        const float away = Away(hand);
        if (std::fabs(hand.out - pull * kTravel) > kReach || away > rim.radius + kReach || away < rim.radius * kInner) return;
        hold.held = true;
        hold.wait = 0.0f;
        hold.last = Around(hand);
        hold.from = hand.out - pull * kTravel;
        pulses[side] = {0.45f, 0.04f};
    }

    void Steering::Turn(const std::array<Hand, 2>& hands, const Rim& rim) {
        float change = 0.0f;
        int count = 0;
        for (int side = 0; side < 2; ++side) {
            Hold& hold = holds[side];
            if (!hold.held) continue;
            ++count;
            const float now = Around(hands[side]);
            if (Away(hands[side]) > rim.radius * kSteady) change += std::remainder(now - hold.last, 360.0f);
            hold.last = now;
        }
        if (count == 0) return;
        const float wanted = angle + change / static_cast<float>(count);
        angle = std::clamp(wanted, -rim.lock, rim.lock);
        const bool stop = std::fabs(wanted) >= rim.lock;
        if (stop && !stopped) {
            for (int side = 0; side < 2; ++side) if (holds[side].held) pulses[side] = {0.6f, 0.04f};
        }
        stopped = stop;
    }

    void Steering::Push(const std::array<Hand, 2>& hands) {
        float sum = 0.0f;
        int count = 0;
        for (int side = 0; side < 2; ++side) {
            if (!holds[side].held) continue;
            sum += hands[side].out - holds[side].from;
            ++count;
        }
        if (count > 0) pull = std::clamp(sum / static_cast<float>(count) / kTravel, -1.0f, 1.0f);
    }

    void Steering::Centre(float speed, float seconds) {
        pull *= std::exp(-9.0f * seconds);
        if (std::fabs(pull) < 0.005f) pull = 0.0f;
        const float rate = 3.0f + std::min(std::fabs(speed) * 0.3f, 5.0f);
        const float back = angle * (1.0f - std::exp(-rate * seconds));
        angle -= std::clamp(back, -kFastest * seconds, kFastest * seconds);
        if (std::fabs(angle) < 0.05f) angle = 0.0f;
        stopped = false;
    }

    void Steering::Honk(int side, const Hand& hand, const Rim& rim) {
        const bool pushed = !holds[side].held && Away(hand) < rim.radius * kHorn && hand.out < kHornFront && hand.out > -kHornBack;
        if (pushed && !honking[side]) pulses[side] = {0.35f, 0.05f};
        honking[side] = pushed;
    }

    void Steering::Step(const std::array<Hand, 2>& hands, const Rim& rim, float speed, float seconds) {
        pulses = {};
        for (int side = 0; side < 2; ++side) Grab(side, hands[side], rim, seconds);
        if (Held()) {
            Turn(hands, rim);
            Push(hands);
        } else {
            Centre(speed, seconds);
        }
        for (int side = 0; side < 2; ++side) Honk(side, hands[side], rim);
        share = std::clamp(angle / std::max(rim.lock, 1.0f), -1.0f, 1.0f);
    }

    void Steering::LetGo() {
        for (Hold& hold : holds) hold = Hold{};
        honking = {};
        pulses = {};
    }

    void Steering::Reset() {
        LetGo();
        angle = 0.0f;
        share = 0.0f;
        pull = 0.0f;
        stopped = false;
    }
}
