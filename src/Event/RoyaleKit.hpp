#pragma once

#include "Bundle.hpp"
#include "Scene.hpp"

#include <array>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::Royale {
    using Game::Color;
    using Game::Quaternion;
    using Game::Vector3;

    class Piece {
    public:
        Piece() = default;
        ~Piece() { Clear(); }
        Piece(const Piece&) = delete;
        Piece& operator=(const Piece&) = delete;

        void Set(::GameObject* made);
        void Clear() { object.Destroy(); }
        bool Alive() const { return object.Get() != nullptr; }
        bool Shown() const { return on; }
        void Show(bool next);
        void Hang(::Transform* parent, const Scene::Pose& pose);
        void Put(Vector3 position, Quaternion rotation);
        void PutLocal(Vector3 position, Quaternion rotation);
        void Size(Vector3 scale);
        void Dye(const Color& colour);
        void Solid(bool next);
        Scene::Pose World() const;
        ::Transform* Place() const { return place.Get(); }

    private:
        Game::Ref<::GameObject> object;
        Game::Ref<::Transform> place;
        Game::Ref<::Renderer> paint;
        bool on = true;
        bool solid = true;
    };

    class Kit {
    public:
        explicit Kit(const std::filesystem::path& scenery);
        ~Kit();
        Kit(const Kit&) = delete;
        Kit& operator=(const Kit&) = delete;

        bool Load();
        std::string Words() const { return bundle.Words(); }
        bool Alive() const { return root.Get() != nullptr; }
        void Move(Vector3 place);
        std::vector<std::string> Names(const std::string& path) const;
        bool Take(Piece& piece, const std::string& path) const;
        void Lift(const std::string& path) const;
        void Copy(Piece& piece, const std::string& path) const;
        Vector3 Middle(const std::string& path) const;
        void Play(const std::string& name, Vector3 place, float volume = 1.0f, float pitch = 1.0f);
        void Hum(const std::string& name, Vector3 place, float volume);

    private:
        struct Voice {
            Game::Ref<::GameObject> object;
            Game::Ref<::Transform> place;
            Game::Ref<::AudioSource> source;
        };

        struct Sound {
            Game::Ref<::GameObject> original;
            std::deque<Voice> voices;
            std::size_t next = 0;
        };

        ::Transform* Find(const std::string& path) const;
        bool Add(Sound& sound);

        Bundle bundle;
        Game::Ref<::GameObject> root;
        Game::Ref<::Transform> top;
        Game::Pin held;
        std::map<std::string, Sound> sounds;
    };

    ::GameObject* NewObject(const std::string& name);
    std::optional<Game::RaycastHit> Wall(Vector3 from, Vector3 way, float reach);
    bool Clear(Vector3 from, Vector3 to);
    std::optional<float> Floor(Vector3 from, float reach);
}
