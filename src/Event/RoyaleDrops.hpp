#pragma once

#include "RoyaleArmory.hpp"
#include "RoyaleTypes.hpp"

#include <map>
#include <optional>

namespace BloodedVR::Royale {
    class Drops {
    public:
        Drops(Kit& kit, Armory& armory, Vector3 spot) : kit(kit), armory(armory), spot(spot) {}
        Drops(const Drops&) = delete;
        Drops& operator=(const Drops&) = delete;

        void Add(const Loot& loot, std::optional<Vector3> from);
        std::optional<Drop> Take(int id);
        std::optional<Drop> Near(Vector3 place, float reach) const;
        void Frame(Vector3 island, Vector3 eye, float time, float seconds);

    private:
        struct Lying {
            Drop drop;
            Vector3 from{0, 0, 0};
            float age = 0.0f;
            bool close = false;
            Piece piece;
        };

        void Sort(Vector3 eye);

        Kit& kit;
        Armory& armory;
        Vector3 spot;
        std::map<int, Lying> lying;
        double nextLook = 0.0;
    };
}
