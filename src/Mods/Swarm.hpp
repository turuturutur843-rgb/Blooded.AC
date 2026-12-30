#pragma once

#include "Game.hpp"

#include <cstddef>
#include <functional>
#include <list>

namespace BloodedVR {
    struct Swarm {
        using Skip = std::function<bool(::Component*)>;
        using Field = std::function<Game::Vector3(Game::Vector3)>;
        using Inside = std::function<bool(Game::Vector3)>;

        void Collect(Game::Vector3 centre, float range, std::size_t most, const Skip& skip = {});
        void Move(const Field& velocity);
        void Fling(const Field& velocity);
        void Keep(const Inside& inside);
        void Release();
        static void Tick();
        bool Empty() const { return caught.empty(); }
        std::size_t Size() const { return caught.size(); }
        static Game::Vector3 MissPlayers(Game::Vector3 position, Game::Vector3 velocity);

    private:
        struct Caught {
            Game::Ref<::Component> item;
            Game::Ref<::Rigidbody> body;
            bool gravity = true;
            bool mine = false;
            bool flung = false;
            double nextClaim = 0.0;
        };

        std::list<Caught> caught;
        int turn = 0;

        static void Drop(Caught& entry);
        static void Check(Caught& entry, ::Component* item);
    };
}
