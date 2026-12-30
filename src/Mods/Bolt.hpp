#pragma once

#include "Game.hpp"

#include <random>
#include <vector>

namespace BloodedVR {
    inline std::vector<Game::Vector3> Zigzag(Game::Vector3 from, Game::Vector3 to, float wide, int pieces) {
        static std::minstd_rand random;
        std::uniform_real_distribution<float> side(-wide, wide);
        std::vector<Game::Vector3> points;
        for (int i = 0; i <= pieces; ++i) {
            const Game::Vector3 at = Game::Vector3::Lerp(from, to, static_cast<float>(i) / static_cast<float>(pieces));
            points.push_back(i == 0 || i == pieces ? at : at + Game::Vector3(side(random), side(random), side(random)));
        }
        return points;
    }
}
