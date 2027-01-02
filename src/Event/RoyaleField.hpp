#pragma once

#include "RoyaleKit.hpp"
#include "RoyaleMath.hpp"

#include <array>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace BloodedVR::Royale {
    class Field {
    public:
        struct View {
            Vector3 eye{0, 0, 0};
            Vector3 island{0, 0, 0};
            float time = 0.0f;
            float seconds = 0.0f;
            std::optional<Pose> bus;
            bool rides = false;
            std::optional<Pose> throne;
            std::optional<Vector3> stand;
            std::optional<Circle> ring;
            std::optional<Circle> next;
            Vector3 me{0, 0, 0};
            float yaw = 0.0f;
        };

        Field(Kit& kit, Vector3 spot);
        ~Field();
        Field(const Field&) = delete;
        Field& operator=(const Field&) = delete;

        bool Warm();
        void Frame(const View& view);
        void Open(int chest, bool now);
        bool Opened(int chest) const { return opened.contains(chest); }
        int ChestNear(Vector3 place, float reach) const;
        Vector3 ChestSpot(int chest) const;
        Vector3 Slot(int number) const;
        std::string Name(Vector3 place) const;
        float Edge() const { return radius; }

    private:
        struct Chest {
            Vector3 place{0, 0, 0};
            float yaw = 0.0f;
            float lid = 0.0f;
        };

        struct Spot {
            std::string name;
            float x = 0.0f;
            float z = 0.0f;
            float radius = 0.0f;
        };

        struct Shown {
            int chest = -1;
            Piece box;
            Piece lid;
            Piece beam;
        };

        struct Detail {
            Piece piece;
            Vector3 middle{0, 0, 0};
        };

        void Read();
        void Near(Vector3 eye);
        void DrawChests(const View& view);

        Kit& kit;
        Vector3 spot;
        float radius = 200.0f;
        std::vector<Chest> chests;
        std::vector<Spot> spots;
        std::vector<Vector3> slots;
        std::set<int> opened;
        std::size_t warmed = 0;
        std::size_t solids = 0;
        Piece land;
        Piece sky;
        Piece wall;
        Piece bus;
        Piece throne;
        Piece stand;
        std::array<Piece, 2> fans;
        std::array<Piece, 2> flames;
        std::deque<Detail> details;
        std::deque<Shown> shown;
        double nextLook = 0.0;
        bool placed = false;
        Vector3 drawn{0, 0, 0};
    };
}
