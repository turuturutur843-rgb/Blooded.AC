#pragma once

#include "RoyaleArmory.hpp"
#include "RoyaleBoard.hpp"
#include "RoyaleDrops.hpp"
#include "RoyaleField.hpp"
#include "RoyaleMath.hpp"
#include "RoyaleShots.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::Royale {
    class Fight {
    public:
        Fight(Kit& kit, Armory& armory, Field& field, Drops& drops, Shots& shots, const Match& match)
            : kit(kit), armory(armory), field(field), drops(drops), shots(shots), match(match) {}
        Fight(const Fight&) = delete;
        Fight& operator=(const Fight&) = delete;

        void Take(const Me& next);
        void Tick(const std::vector<Target>& targets, bool able);
        void Frame(float seconds, bool able);
        void Fill(Board::View& view) const;
        void Fill(Stance& stance) const;
        std::string Title(const Held& gun) const;

    private:
        struct Load {
            int ammo = 0;
            double ready = 0.0;
        };

        const Held& Gun() const { return me.guns[static_cast<std::size_t>(active)]; }
        const Weapon& Use(const Held& gun) const { return match.weapons[static_cast<std::size_t>(gun.weapon)]; }
        Load& Loaded() { return loads[static_cast<std::size_t>(active)]; }
        bool Known(const Held& gun) const { return gun.Real() && gun.weapon < static_cast<int>(match.weapons.size()); }
        std::optional<Pose> Barrel() const;
        void Switch(int slot);
        void Reload();
        void Shoot(const std::vector<Target>& targets);
        void Reach();

        Kit& kit;
        Armory& armory;
        Field& field;
        Drops& drops;
        Shots& shots;
        const Match& match;
        Me me;
        std::array<Load, 2> loads;
        int active = 0;
        int count = 0;
        bool left = false;
        bool emoting = false;
        double nextShot = 0.0;
        double wanted = 0.0;
        double nextOpen = 0.0;
        double nextPick = 0.0;
        float kick = 0.0f;
        std::string hint;
        Piece gun;
        Piece dot;
        Game::Ref<::Transform> holding;
        Held carried;
    };
}
