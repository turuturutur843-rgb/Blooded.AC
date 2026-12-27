#include "Plugins.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Labels.hpp"
#include "LinePool.hpp"
#include "Mods.hpp"
#include "Scene.hpp"
#include "SpawnPace.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <dlfcn.h>

#include <bloodedvr_plugin.hpp>

namespace BloodedVR::Plugins {
    namespace {
        using Game::Color;
        using Game::Quaternion;
        using Game::Vector3;

        constexpr std::size_t kMostBeams = 64;

        std::deque<Game::Line> beams;
        std::size_t used = 0;

        Vector3 From(BloodedVRVec3 v) { return {v.x, v.y, v.z}; }
        BloodedVRVec3 To(Vector3 v) { return {v.x, v.y, v.z}; }
        bool Fine(BloodedVRVec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
        bool Ready() { return Game::player && Game::player->Alive() && Game::player->Rigid() && Game::player->Head(); }

        BloodedVRPose Pose(Vector3 position, Quaternion rotation) { return {To(position), {rotation.x, rotation.y, rotation.z, rotation.w}}; }

        int Input(BloodedVRInput* out) {
            if (!out) return 0;
            const Game::Input& input = Game::input;
            const std::pair<bool Game::Buttons::*, std::uint32_t> buttons[] = {
                    {&Game::Buttons::a, bloodedvr::A},
                    {&Game::Buttons::b, bloodedvr::B},
                    {&Game::Buttons::x, bloodedvr::X},
                    {&Game::Buttons::y, bloodedvr::Y},
                    {&Game::Buttons::leftGrip, bloodedvr::LeftGrip},
                    {&Game::Buttons::rightGrip, bloodedvr::RightGrip},
                    {&Game::Buttons::leftTrigger, bloodedvr::LeftTrigger},
                    {&Game::Buttons::rightTrigger, bloodedvr::RightTrigger},
                    {&Game::Buttons::leftStick, bloodedvr::LeftStick},
                    {&Game::Buttons::rightStick, bloodedvr::RightStick},
            };
            *out = {};
            for (const auto& [button, bit] : buttons) {
                if (input.now.*button) out->held |= bit;
                if (input.Pressed(button)) out->pressed |= bit;
            }
            out->leftX = input.leftX;
            out->leftY = input.leftY;
            out->rightX = input.rightX;
            out->rightY = input.rightY;
            return 1;
        }

        int Head(BloodedVRPose* out) {
            if (!out || !Ready()) return 0;
            ::Transform* head = Game::player->Head();
            *out = Pose(head->GetPosition(), head->GetRotation());
            return 1;
        }

        int Hand(int left, BloodedVRPose* out) {
            if (!out || !Ready()) return 0;
            const Scene::Pose hand = Scene::HandPose(left != 0);
            *out = Pose(hand.position, hand.rotation);
            return 1;
        }

        int Velocity(BloodedVRVec3* out) {
            if (!out || !Ready()) return 0;
            *out = To(Game::player->Rigid()->GetVelocity());
            return 1;
        }

        void SetVelocity(BloodedVRVec3 value) {
            if (Fine(value) && Ready()) Game::player->Rigid()->SetVelocity(From(value));
        }

        void Teleport(BloodedVRVec3 position) {
            if (Fine(position) && Ready()) Mods::TeleportTo(position.x, position.y, position.z);
        }

        int Raycast(BloodedVRVec3 from, BloodedVRVec3 direction, float distance, BloodedVRHit* out) {
            if (!out || !Fine(from) || !Fine(direction) || !(distance > 0.0f) || !Ready()) return 0;
            const Vector3 way = From(direction);
            if (way.sqrMagnitude() < 0.000001f) return 0;
            Game::RaycastHit hit;
            if (!Game::Raycast(From(from), Vector3::Normalize(way), hit, std::min(distance, 1000.0f), Game::kMapLayers)) return 0;
            *out = {To(hit.point), To(hit.normal), hit.distance};
            return 1;
        }

        int SpawnItem(const char* id, BloodedVRVec3 position, BloodedVRQuat rotation, BloodedVRVec3 velocity) {
            if (!id || !*id || !Fine(position) || !Fine(velocity) || !Ready() || !ItemMods::CanSpawn() || !SpawnPace::Ready()) return 0;
            ::Component* item = ItemMods::Spawn(id, From(position), {rotation.x, rotation.y, rotation.z, rotation.w});
            if (!item || !item->Alive()) return 0;
            ItemMods::Hold(item);
            if (From(velocity).sqrMagnitude() > 0.0f) ItemMods::Push(item, From(velocity));
            return 1;
        }

        int Player(int index, BloodedVRPlayer* out) {
            const auto players = Runtime::Players();
            if (!out || index < 0 || index >= static_cast<int>(players.size())) return 0;
            const PlayerEntry& entry = players[static_cast<std::size_t>(index)];
            *out = {};
            std::snprintf(out->name, sizeof out->name, "%s", entry.name.c_str());
            out->position = {entry.position[0], entry.position[1], entry.position[2]};
            out->distance = entry.distance;
            return 1;
        }

        void Label(void* plugin, const char* text, BloodedVRVec3 position, float size, BloodedVRColor color) {
            if (!text || !Fine(position) || !(size > 0.0f) || !Ready()) return;
            Labels::Draw(reinterpret_cast<std::uintptr_t>(plugin), text, From(position), std::min(size, 5.0f), {color.r, color.g, color.b});
        }

        void Beam(BloodedVRVec3 from, BloodedVRVec3 to, float width, BloodedVRColor color) {
            if (!Fine(from) || !Fine(to) || !(width > 0.0f) || used >= kMostBeams || !Ready()) return;
            if (used == beams.size()) beams.emplace_back();
            beams[used++].Draw({From(from), From(to)}, std::min(width, 1.0f), Color(color.r, color.g, color.b, 1.0f), true);
        }

        void Vibrate(int left, float strength, float seconds) {
            if (strength > 0.0f && seconds > 0.0f) Scene::Vibrate(left != 0, std::min(strength, 1.0f), std::min(seconds, 2.0f));
        }

        void* GameSymbol(const char* name) {
            static void* game = dlopen("libil2cpp.so", RTLD_NOW | RTLD_NOLOAD);
            return game && name ? dlsym(game, name) : nullptr;
        }
    }

    void FillGame(BloodedVRApi& api) {
        api.delta = [] { return Game::DeltaTime(); };
        api.ready = [] { return Ready() ? 1 : 0; };
        api.input = Input;
        api.head = Head;
        api.hand = Hand;
        api.velocity = Velocity;
        api.setVelocity = SetVelocity;
        api.teleport = Teleport;
        api.raycast = Raycast;
        api.spawnItem = SpawnItem;
        api.playerCount = [] { return static_cast<int>(Runtime::Players().size()); };
        api.player = Player;
        api.label = Label;
        api.beam = Beam;
        api.vibrate = Vibrate;
        api.gameSymbol = GameSymbol;
    }

    void EndFrame() {
        for (std::size_t i = used; i < beams.size(); ++i) beams[i].Hide();
        used = 0;
    }
}
