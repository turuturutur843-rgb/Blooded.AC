#pragma once

#include "Cast.hpp"
#include "Core.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "SuperSaiyan.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace BloodedVR::Ki {
    enum class Move { None, Blasts, Beam, Bomb, Disc, Warp };

    inline constexpr const char* kBall = "item_metal_ball";
    inline constexpr float kBallWidth = 0.81f;
    inline constexpr int kStrong = 127;
    inline constexpr int kSpark = 44;
    inline constexpr int kFlash = 191;
    inline constexpr int kWind = 188;
    inline constexpr float kPersonal = 1.5f;

    inline Move busy = Move::None;

    inline Move Pose() {
        const float scale = Cast::BodyScale();
        ::Transform* head = Game::player->Head();
        const Game::Vector3 eyes = head->GetPosition();
        const Game::Vector3 left = Game::player->LeftHand()->GetPosition();
        const Game::Vector3 right = Game::player->RightHand()->GetPosition();
        const float over = eyes.y + 0.08f * scale;
        const Game::Vector3 brow = eyes + head->GetForward() * (0.08f * scale) + head->GetUp() * (0.05f * scale);
        if (left.y > over && right.y > over) return Move::Bomb;
        if (Game::Vector3::Distance(right, brow) < 0.2f * scale) return Move::Warp;
        if (right.y > over) return Move::Disc;
        if (Game::Vector3::Distance(left, right) < 0.32f * scale) return Move::Beam;
        return Move::Blasts;
    }

    inline bool Start(Move move) {
        if (busy != Move::None || Pose() != move) return false;
        busy = move;
        return true;
    }

    inline void End(Move move) {
        if (busy == move) busy = Move::None;
    }

    inline bool BothTriggers() {
        const auto& now = Game::input.now;
        return now.leftTrigger && now.rightTrigger;
    }

    inline bool BothPressed() {
        return BothTriggers() && (Game::input.Pressed(&Game::Buttons::leftTrigger) || Game::input.Pressed(&Game::Buttons::rightTrigger)) && Cast::Free(true) && Cast::Free(false);
    }

    inline int Hue() {
        constexpr int hues[] = {165, 32, 200, 0, 85};
        return hues[static_cast<std::size_t>(Options::kiColor.Int())];
    }

    inline Game::Color Tint(float alpha) {
        constexpr float tints[][3] = {{0.45f, 0.85f, 1.0f}, {1.0f, 0.85f, 0.35f}, {0.75f, 0.45f, 1.0f}, {1.0f, 0.35f, 0.3f}, {0.45f, 1.0f, 0.5f}};
        const auto& tint = tints[static_cast<std::size_t>(Options::kiColor.Int())];
        return {tint[0], tint[1], tint[2], alpha};
    }

    inline Game::Quaternion Tumble() {
        const float turn = static_cast<float>(std::fmod(Runtime::Now(), 60.0));
        return Game::Spin(Game::kUp, turn * 9.0f) * Game::Spin(Game::Vector3(1.0f, 0.0f, 0.0f), turn * 6.0f);
    }

    inline bool Show(Cast::Summon& ball, Game::Vector3 position, float width, int hue) {
        const float scale = width / kBallWidth;
        if (!ball.Have(kBall, position, hue, kStrong, scale)) return false;
        ball.prop.Resize(Prop::SizeFor(scale));
        ball.prop.Move(position, Tumble());
        return true;
    }

    inline float Range(float share) { return Options::kiRange.Float() * share * SuperSaiyan::Boost(); }
}
