#pragma once

#include "Game.hpp"

#include <functional>
#include <string>
#include <vector>

namespace BloodedVR {
    inline const std::vector<std::string> kGunNames = {
            "Laser Pointer", "Teleport Gun", "Fly Towards Gun", "Item Gun", "Monster Gun", "Effect Gun", "Prefab Gun", "Prefab Delete Gun",
            "Random Item Gun", "Projectile Gun", "Builder Mode", "Air Strike", "Loot Gun", "Rig Gun", "Kill Gun", "Fling Gun",
            "Teleport To Me", "Copy Name Gun", "Copy Pose Gun", "Copy Avatar Gun", "Copy Voice Gun", "Jelly Gun", "Rain Items Gun", "Orbital Strike Cannon",
    };

    class Gun {
    public:
        using Action = std::function<void(const Game::RaycastHit&)>;

        void Tick(float repeatDelay, const Action& action, bool needsHit = true);
        void Hide();
        const Game::RaycastHit* Target() const { return aimed ? &target : nullptr; }
        Game::Vector3 From() const { return from; }
        Game::Vector3 Toward() const { return toward; }
        bool Aiming() const { return active; }

    private:
        Game::Line line;
        Game::Ref<::GameObject> pointer;
        double nextShot = 0.0;
        bool wasFiring = false;
        bool aimed = false;
        bool active = false;
        Game::Vector3 from;
        Game::Vector3 toward;
        Game::RaycastHit target;
    };
}
