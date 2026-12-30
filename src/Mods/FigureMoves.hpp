#pragma once

#include "Cast.hpp"
#include "Core.hpp"
#include "FigurePlan.hpp"
#include "Motion.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Figure {
    inline Game::Vector3 ArmWay(bool left) {
        using namespace Game;
        constexpr float kStretched = 0.45f;
        const float scale = Cast::BodyScale();
        ::Transform* head = player->Head();
        const Vector3 side = Flat(head->GetRight()) * ((left ? -0.18f : 0.18f) * scale);
        const Vector3 way = Hand(left)->GetPosition() - (head->GetPosition() + kDown * (0.25f * scale) + side);
        const float far = way.magnitude();
        if (far < 0.05f * scale) return kDown;
        const float straight = std::min(far / (kStretched * scale), 1.0f);
        return Vector3::Normalize(way * (straight / far) + kDown * std::sqrt(1.0f - straight * straight));
    }

    inline Game::Vector3 Ahead() {
        const Game::Vector3 ahead = Game::Flat(Game::player->Head()->GetForward());
        return ahead.sqrMagnitude() > 0.5f ? ahead : Game::Vector3(0.0f, 0.0f, 1.0f);
    }
}
