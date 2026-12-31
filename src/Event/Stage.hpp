#pragma once

#include "Game.hpp"
#include "Timeline.hpp"

#include <array>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace BloodedVR {
    class Stage {
    public:
        static constexpr int kFloes = 10;

        static bool Supported();

        explicit Stage(const std::filesystem::path& file);
        ~Stage();
        Stage(const Stage&) = delete;
        Stage& operator=(const Stage&) = delete;

        bool Load();
        const Timeline& Times() const { return *times; }
        ::GameObject* Root() const { return root.Get(); }
        void Wake();
        void Pose(float time);
        void Place(Game::Vector3 centre, float yaw);
        void Float(int floe, std::optional<Game::Vector3> place);
        void Light(float time, bool visible, float flash);
        void Fit(Game::Vector3 eye, float farClip);

    private:
        struct Part {
            Game::Ref<::GameObject> object;
            std::vector<Timeline::Span> spans;
            bool on = false;
        };

        struct Floe {
            Game::Ref<::GameObject> object;
            ::Transform* place = nullptr;
            float height = 0.0f;
            bool on = false;
        };

        void Build();
        void CheckShaders(::GameObject* made);
        void FindSky(::GameObject* made);
        void Switch(Part& part, bool on);

        Game::Pin opening;
        Game::Pin loading;
        Game::Pin reading;
        Game::Ref<::AssetBundle> bundle;
        Game::Ref<::GameObject> root;
        Game::Pin held;
        std::vector<::Transform*> nodes;
        std::unique_ptr<Timeline> times;
        std::map<int, Part> parts;
        std::map<int, Game::Ref<::SkinnedMeshRenderer>> faces;
        std::array<Floe, kFloes> floes;
        Game::Ref<::GameObject> skyObject;
        ::Transform* sky = nullptr;
        float skyScale = 700.0f;
        bool skyOn = true;
        Game::Vector3 centre;
        float turn = 0.0f;
        bool placed = false;
    };
}
