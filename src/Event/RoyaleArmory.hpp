#pragma once

#include "RoyaleKit.hpp"
#include "RoyaleTypes.hpp"

#include <array>
#include <deque>
#include <map>
#include <string>

namespace BloodedVR::Royale {
    inline constexpr int kArrow = 102;
    inline constexpr int kRocket = 103;

    class Armory {
    public:
        explicit Armory(const Match& match) : match(match) {}
        ~Armory();
        Armory(const Armory&) = delete;
        Armory& operator=(const Armory&) = delete;

        static bool Supported();
        static ::Transform* Hand(Game::NetPlayer* owner, bool left);

        bool Step();
        bool Has(int kind) const;
        bool Make(Piece& piece, int kind, int rank);
        Vector3 Muzzle(const Held& gun) const;
        float Size(int kind, int rank) const;
        Scene::Pose Grip(const Held& gun, bool left) const;
        bool Shot(int weapon, Vector3 place, float volume) const;
        void Empty(int weapon, Vector3 place) const;
        void Reload(int weapon, Vector3 place) const;

    private:
        struct Part {
            Game::Pin mesh;
            Game::Pin paints;
            Scene::Pose pose;
        };

        struct Model {
            std::deque<Part> parts;
            Vector3 muzzle{0.0f, 0.05f, 0.35f};
            std::array<Scene::Pose, 2> grips;
            bool offset = true;
            Game::Pin shot;
            Game::Pin empty;
            Game::Pin reload;
            std::map<int, Game::Ref<::GameObject>> made;
        };

        void Read(int kind, const std::string& item);
        void ReadParts(Model& model, ::Component* prefab, ::Transform* base, bool rocket) const;
        void ReadUse(Model& model, ::Component* prefab, ::Component* grabbable, ::Transform* base) const;
        void Build(::GameObject* holder, const Model& model, const Rank* rank);

        const Match& match;
        std::map<int, Model> models;
        std::deque<Game::Pin> coats;
        std::size_t next = 0;
    };
}
