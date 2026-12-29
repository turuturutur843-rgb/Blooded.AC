#include "Spectate.hpp"
#include "Game.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include <json.hpp>
#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <set>
#include <string>
namespace BloodedVR::Spectate {
    using namespace Game;
    using nlohmann::json;
    namespace {
        struct Ghost { std::array<Ref<::GameObject>, 12> parts; double seen = 0.0; };
        std::map<std::uint32_t, Ghost> ghosts;
        Ref<::Component> camera;
        double nextFrame = 0.0;
        bool cameraAttempted = false;
        bool ReadVector(const json& value, Vector3& result) {
            if (!value.is_array() || value.size() != 3 || !value[0].is_number() || !value[1].is_number() || !value[2].is_number()) return false;
            result = Vector3(value[0].get<float>(), value[1].get<float>(), value[2].get<float>());
            return true;
        }
        json Vector(const Vector3& value) { return json::array({value.x, value.y, value.z}); }
        ::GameObject* MakeMarker(float size, Color colour) {
            try { return Game::Primitive(static_cast<::PrimitiveType>(0), Vector3(), Quaternion(), Vector3(size, size, size), colour, false); }
            catch (...) { return nullptr; }
        }
        void ClearCamera() {
            ::Component* item = camera.Get();
            if (item) ::GameObject::Destroy(item->GetGameObject());
            camera.Set(nullptr);
            cameraAttempted = false;
        }
        void HideGhosts() {
            for (auto& entry : ghosts) for (auto& part : entry.second.parts) part.Destroy();
            ghosts.clear();
        }
        void MakeCamera() {
            if (camera.Get() || cameraAttempted) return;
            cameraAttempted = true;
            NetPlayer* local = NetPlayer::Local();
            ::Transform* head = local ? local->Part("headFollower") : nullptr;
            if (!head || !head->Alive()) return;
            const Vector3 position = head->GetPosition() + head->GetForward() * 0.3f;
            auto* item = reinterpret_cast<::Component*>(Game::SpawnItem("item_disposable_camera", position, head->GetRotation()));
            if (!item || !item->Alive()) return;
            camera.Set(item);
            ::GameObject* root = item->GetGameObject();
            if (root) {
                auto* colliders = root->GetComponentsInChildren(::Collider::GetType());
                if (colliders) for (::Component* component : colliders->ToVector()) {
                    auto* collider = reinterpret_cast<::Collider*>(component);
                    if (collider && collider->Alive()) collider->SetEnabled(false);
                }
            }
            auto* body = reinterpret_cast<::Rigidbody*>(root ? root->GetComponentInChildren(::Rigidbody::GetType(), true) : nullptr);
            if (body && body->Alive()) { body->SetVelocity(Vector3()); body->SetUseGravity(false); body->SetIsKinematic(true); }
        }
        void UpdateCamera() {
            ::Component* item = camera.Get();
            NetPlayer* local = NetPlayer::Local();
            ::Transform* head = local ? local->Part("headFollower") : nullptr;
            if (!head || !head->Alive()) { ClearCamera(); return; }
            if (!item) { MakeCamera(); item = camera.Get(); }
            if (!item) return;
            ::Transform* transform = item->GetTransform();
            if (!transform || !transform->Alive()) return;
            transform->SetPosition(head->GetPosition() + head->GetForward() * 0.3f - Vector3(0.0f, 0.08f, 0.0f));
            transform->SetRotation(head->GetRotation());
        }
        void SendLocalFrame() {
            NetPlayer* local = NetPlayer::Local();
            if (!local) return;
            ::Transform* head = local->Part("headFollower");
            ::Transform* left = local->Part("leftHandFollower");
            ::Transform* right = local->Part("rightHandFollower");
            ::Transform* root = local->GetTransform();
            if (!head || !left || !right || !root) return;
            json parts = json::array({Vector(root->GetPosition()), Vector(head->GetPosition()), Vector(left->GetPosition()), Vector(right->GetPosition())});
            json items = json::array();
            int amount = 0;
            for (UnityObject* object : Game::Objects(Game::Find("GrabbableObject"))) {
                auto* component = reinterpret_cast<::Component*>(object);
                if (!component || !component->Alive()) continue;
                ::Transform* transform = component->GetTransform();
                if (!transform || !transform->Alive()) continue;
                items.push_back(Vector(transform->GetPosition()));
                if (++amount >= 8) break;
            }
            json frame = {{"t","spectate_frame"},{"id",local->PlayerID()},{"name",local->DisplayName()},
                {"frame",{{"parts",parts},{"items",items}}}};
            Online::SendSpectateFrame(frame.dump());
        }
        void DrawFrame(const std::string& text) {
            const json message = json::parse(text, nullptr, false);
            if (!message.is_object()) return;
            const auto id = static_cast<std::uint32_t>(message.value("id", 0));
            if (!id) return;
            const json frame = message.value("frame", json::object());
            const json parts = frame.value("parts", json::array());
            if (!parts.is_array() || parts.size() < 4) return;
            Ghost& ghost = ghosts[id];
            ghost.seen = Runtime::Now();
            const Color bodyColour(0.82f, 0.08f, 0.13f, 0.95f);
            const Color handColour(1.0f, 0.32f, 0.36f, 0.95f);
            for (std::size_t i = 0; i < 4; ++i) {
                Vector3 position;
                if (!ReadVector(parts[i], position)) continue;
                ::GameObject* object = ghost.parts[i].Get();
                if (!object) { object = MakeMarker(i == 1 ? 0.19f : i == 0 ? 0.25f : 0.085f, i < 2 ? bodyColour : handColour); ghost.parts[i].Set(object); }
                if (object && object->Alive()) object->GetTransform()->SetPosition(position);
            }
            const json items = frame.value("items", json::array());
            for (std::size_t i = 0; i < 8; ++i) {
                if (i >= items.size()) { ghost.parts[i + 4].Destroy(); continue; }
                Vector3 position;
                if (!ReadVector(items[i], position)) continue;
                ::GameObject* object = ghost.parts[i + 4].Get();
                if (!object) { object = MakeMarker(0.07f, Color(0.95f, 0.78f, 0.16f, 0.95f)); ghost.parts[i + 4].Set(object); }
                if (object && object->Alive()) object->GetTransform()->SetPosition(position);
            }
        }
    }
    void SetEnabled(bool enabled) {
        Online::SetSpectateWatching(enabled);
        if (!enabled) { ClearCamera(); HideGhosts(); Runtime::Notify("Spectate", "Spectating stopped"); }
        else { cameraAttempted = false; Runtime::Notify("Spectate", "3D spectating enabled. Camera indicator is visible in-world."); }
    }
    void SpawnItem(const std::string& item) {
        if (item.empty() || item.size() > 96 || !std::all_of(item.begin(), item.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; })) return;
        NetPlayer* local = NetPlayer::Local();
        ::Transform* head = local ? local->Part("headFollower") : nullptr;
        if (!head || !head->Alive()) { Runtime::Notify("Spectate", "Join a room before spawning an item"); return; }
        const Vector3 position = head->GetPosition() + head->GetForward() * 1.2f;
        auto* spawned = reinterpret_cast<::Component*>(Game::SpawnItem(item, position, head->GetRotation()));
        if (!spawned || !spawned->Alive()) Runtime::Notify("Spectate", "Could not spawn " + item);
    }
    void Tick() {
        if (!Online::Connected()) { ClearCamera(); HideGhosts(); return; }
        if (!Online::SpectateWatching()) { ClearCamera(); HideGhosts(); return; }
        UpdateCamera();
        const double now = Runtime::Now();
        if (now >= nextFrame) { nextFrame = now + 0.12; if (Online::SpectateSharing()) SendLocalFrame(); }
        std::set<std::uint32_t> seen;
        for (const std::string& frame : Online::SpectateFrames()) {
            const json parsed = json::parse(frame, nullptr, false);
            if (parsed.is_object()) seen.insert(static_cast<std::uint32_t>(parsed.value("id", 0)));
            DrawFrame(frame);
        }
        for (auto it = ghosts.begin(); it != ghosts.end();) {
            if (!seen.contains(it->first) || now - it->second.seen > 2.0) {
                for (auto& part : it->second.parts) part.Destroy();
                it = ghosts.erase(it);
            } else ++it;
        }
    }
}