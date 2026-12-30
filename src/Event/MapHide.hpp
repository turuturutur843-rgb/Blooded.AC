#pragma once

#include "Game.hpp"
#include "Pace.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_set>
#include <vector>

namespace BloodedVR {
    class MapHide {
    public:
        static void InstallHooks();

        MapHide() = default;
        ~MapHide();
        MapHide(const MapHide&) = delete;
        MapHide& operator=(const MapHide&) = delete;

        void Look();
        void Spare(::GameObject* root) { spared.Set(root); }
        void Step();
        bool Ready() const { return ready; }
        void Hide();
        void Show();

    private:
        struct Thing {
            ::Renderer* renderer = nullptr;
            std::uint32_t layers = 0;
            bool gone = false;
        };

        struct Item {
            Thing thing;
            Game::Vector3 at;
        };

        struct Found {
            ::Component* object = nullptr;
            bool canvas = false;
        };

        void Take(BNM::MonoType* type, bool canvas);
        void Sort(const Found& found);
        void Check(Item& item);
        void Keep();
        void Blind();
        void See();
        static void Put(Thing& thing, bool gone);

        std::deque<Game::Pin> held;
        std::unordered_set<void*> known;
        std::vector<Found> pending;
        std::size_t next = 0;
        std::vector<Thing> things;
        std::vector<Item> items;
        std::vector<::Canvas*> canvases;
        std::size_t turn = 0;
        Game::Ref<::Camera> camera;
        Game::Ref<::GameObject> spared;
        int seen = 0;
        int blind = 0;
        bool culls = false;
        int scenes = 0;
        double again = 0.0;
        Pace count;
        bool ready = false;
        bool hidden = false;
    };
}
