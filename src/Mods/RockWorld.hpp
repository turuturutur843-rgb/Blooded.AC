#pragma once

#include "Game.hpp"
#include "RockPlan.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace BloodedVR::Rock {
    enum class State { Ready, Far, Loading, Locked, Gone };

    class World {
    public:
        static bool Supported();
        static std::shared_ptr<World> Find(const Game::RaycastHit& hit);

        bool Holds(const Game::RaycastHit& hit) const;
        State Check();
        const Grid& Shape() const { return grid; }
        const Frame& Place() const { return frame; }
        bool Floating() const { return floating; }
        const std::vector<Cell>& Core() const { return core; }
        std::vector<std::uint8_t> Read() const;
        std::vector<int> Space() const;
        void Apply(const std::vector<Change>& changes);

    private:
        Game::Ref<::Component> group;
        std::deque<Game::Ref<::Component>> pieces;
        Grid grid;
        Frame frame;
        std::vector<Cell> core;
        bool floating = false;
    };
}
