#include "Spectate.hpp"
#include "Game.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include <json.hpp>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <string>
namespace BloodedVR::Spectate {
    using namespace Game;
    using nlohmann::json;
    namespace {
        struct Ghost { std::array<Ref<::GameObject>, 16> parts; double seen = 0.0; };
        std::map<std::uint32_t, Ghost> ghosts;
        Ref<::Component> camera;
        double nextFrame = 0.0;
        bool cameraAttempted = false;
        double cameraRetryAt = 0.0;
        bool ReadVector(const json& value, Vector3& result) {
            if (!value.is_array() || value.size() != 3 || !value[0].is_number() || !value[1].is_number() || !value[2].is_number()) return false;
            result = Vector3(value[0].get<float>(), value[1].get<float>(), value[2].get<float>());
            return true;
        }
        json Vector(const Vector3& value) { return json::array({value.x, value.y, value.z}); }
        json Rotation(const Quaternion& value) { return json::array({value.x, value.y, value.z, value.w}); }
        bool ReadRotation(const json& value, Quaternion& result) {
            if (!value.is_array() || value.size() != 4) return false;
            for (const auto& part : value) if (!part.is_number() || !std::isfinite(part.get<float>())) return false;
            result.x = value[0].get<float>(); result.y = value[1].get<float>();
            result.z = value[2].get<float>(); result.w = value[3].get<float>();
            return true;
        }
        Quaternion AlignUp(const Vector3& direction) {
            const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
            Quaternion result{};
            if (length < 0.0001f) return result;
            const float x = direction.x / length;
            const float y = direction.y / length;
            const float z = direction.z / length;
            const float dot = std::clamp(y, -1.0f, 1.0f);
            if (dot < -0.9999f) { result.x = 1.0f; result.w = 0.0f; return result; }
            const float scale = std::sqrt((1.0f + dot) * 2.0f);
            result.x = z / scale;
            result.y = 0.0f;
            result.z = -x / scale;
            result.w = scale * 0.5f;
            return result;
        }
        void PlaceSegment(Ref<::GameObject>& reference, const Vector3& from, const Vector3& to, float radius, Color colour) {
            const Vector3 delta = to - from;
            const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
            if (length < 0.001f) return;
            const Vector3 position = (from + to) * 0.5f;
            const Quaternion rotation = AlignUp(delta);
            ::GameObject* object = reference.Get();
            if (!object) {
                object = Game::Primitive(static_cast<::PrimitiveType>(1), position, rotation, Vector3(radius, length * 0.5f + radius, radius), colour, false);
                reference.Set(object);
            }
            if (object && object->Alive()) {
                ::Transform* transform = object->GetTransform();
                transform->SetPosition(position);
                transform->SetRotation(rotation);
                transform->SetLocalScale(Vector3(radius, length * 0.5f + radius, radius));
            }
        }
        ::GameObject* MakeMarker(float size, Color colour) {
            try { return Game::Primitive(static_cast<::PrimitiveType>(0), Vector3(), Quaternion(), Vector3(size, size, size), colour, false); }
            catch (...) { return nullptr; }
        }
        void ClearCamera() {
            ::Component* item = camera.Get();
            if (item) ::GameObject::Destroy(item->GetGameObject());
            camera.Set(nullptr);
            cameraAttempted = false;
            cameraRetryAt = 0.0;
        }
        void HideGhosts() {
            for (auto& entry : ghosts) for (auto& part : entry.second.parts) part.Destroy();
            ghosts.clear();
        }
        void SecureCamera(::Component* item) {
            if (!item || !item->Alive()) return;
            auto* body = reinterpret_cast<::Rigidbody*>(item->GetComponentInChildren(::Rigidbody::GetType(), true));
            if (body && body->Alive()) { body->SetIsKinematic(true); body->SetVelocity(Vector3()); }
            ::GameObject* root = item->GetGameObject();
            if (!root || !root->Alive()) return;
            auto* colliders = root->GetComponentsInChildren(::Collider::GetType());
            if (colliders) for (::Component* component : colliders->ToVector()) {
                auto* collider = reinterpret_cast<::Collider*>(component);
                if (collider && collider->Alive()) collider->SetEnabled(false);
            }
        }
        void SecureNearbyCamera(const Vector3& position) {
            for (UnityObject* object : Game::Objects(Game::Find("GrabbableObject"))) {
                auto* item = reinterpret_cast<::Component*>(object);
                if (!item || !item->Alive()) continue;
                ::Transform* transform = item->GetTransform();
                if (!transform || !transform->Alive()) continue;
                const Vector3 delta = transform->GetPosition() - position;
                const float distance = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
                if (distance <= 0.0144f) SecureCamera(item);
            }
        }
        void MakeCamera() {
            if (camera.Get() || cameraAttempted || Runtime::Now() < cameraRetryAt) return;
            cameraAttempted = true;
            NetPlayer* local = NetPlayer::Local();
            ::Transform* head = local ? local->Part("headFollower") : nullptr;
            if (!head || !head->Alive()) { cameraAttempted = false; cameraRetryAt = Runtime::Now() + 1.0; return; }
            const Vector3 position = head->GetPosition() + head->GetForward() * 0.3f;
            auto* item = reinterpret_cast<::Component*>(Game::SpawnItem("item_disposable_camera", position, head->GetRotation()));
            if (!item || !item->Alive()) { cameraAttempted = false; cameraRetryAt = Runtime::Now() + 1.0; return; }
            camera.Set(item);
            SecureCamera(item);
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
            json rotations = json::array({Rotation(root->GetRotation()), Rotation(head->GetRotation()), Rotation(left->GetRotation()), Rotation(right->GetRotation())});
            json items = json::array();
            json itemRotations = json::array();
            int amount = 0;
            for (UnityObject* object : Game::Objects(Game::Find("GrabbableObject"))) {
                auto* component = reinterpret_cast<::Component*>(object);
                if (!component || !component->Alive()) continue;
                ::Transform* transform = component->GetTransform();
                if (!transform || !transform->Alive()) continue;
                items.push_back(Vector(transform->GetPosition()));
                itemRotations.push_back(Rotation(transform->GetRotation()));
                if (++amount >= 8) break;
            }
            const Vector3 cameraPosition = head->GetPosition() + head->GetForward() * 0.3f - Vector3(0.0f, 0.08f, 0.0f);
            json frame = {{"t","spectate_frame"},{"id",local->PlayerID()},{"name",local->DisplayName()},
                {"frame",{{"parts",parts},{"rotations",rotations},{"items",items},{"item_rotations",itemRotations},{"camera",Vector(cameraPosition)}}}};
            Online::SendSpectateFrame(frame.dump());
        }
        void DrawFrame(const std::string& text) {
            const json message = json::parse(text, nullptr, false);
            if (!message.is_object()) return;
            const auto id = static_cast<std::uint32_t>(message.value("id", 0));
            if (!id) return;
            const json frame = message.value("frame", json::object());
            const json parts = frame.value("parts", json::array());
            const json rotations = frame.value("rotations", json::array());
            if (!parts.is_array() || parts.size() < 4) return;
            Ghost& ghost = ghosts[id];
            ghost.seen = Runtime::Now();
            Vector3 cameraPosition;
            if (ReadVector(frame.value("camera", json()), cameraPosition)) SecureNearbyCamera(cameraPosition);
            const Color bodyColour(0.82f, 0.08f, 0.13f, 0.95f);
            const Color handColour(1.0f, 0.32f, 0.36f, 0.95f);
            std::array<Vector3, 4> positions{};
            for (std::size_t i = 0; i < 4; ++i) {
                Vector3 position;
                if (!ReadVector(parts[i], position)) continue;
                positions[i] = position;
                ::GameObject* object = ghost.parts[i].Get();
                if (!object) { object = MakeMarker(i == 1 ? 0.19f : i == 0 ? 0.25f : 0.085f, i < 2 ? bodyColour : handColour); ghost.parts[i].Set(object); }
                if (object && object->Alive()) {
                    object->GetTransform()->SetPosition(position);
                    Quaternion rotation{};
                    if (rotations.is_array() && rotations.size() > i && ReadRotation(rotations[i], rotation)) object->GetTransform()->SetRotation(rotation);
                }
            }
            PlaceSegment(ghost.parts[12], positions[0], positions[1], 0.13f, bodyColour);
            PlaceSegment(ghost.parts[13], positions[1], positions[2], 0.065f, handColour);
            PlaceSegment(ghost.parts[14], positions[1], positions[3], 0.065f, handColour);
            const json items = frame.value("items", json::array());
            const json itemRotations = frame.value("item_rotations", json::array());
            for (std::size_t i = 0; i < 8; ++i) {
                if (i >= items.size()) { ghost.parts[i + 4].Destroy(); continue; }
                Vector3 position;
                if (!ReadVector(items[i], position)) continue;
                ::GameObject* object = ghost.parts[i + 4].Get();
                if (!object) { object = MakeMarker(0.07f, Color(0.95f, 0.78f, 0.16f, 0.95f)); ghost.parts[i + 4].Set(object); }
                if (object && object->Alive()) {
                    object->GetTransform()->SetPosition(position);
                    Quaternion rotation{};
                    if (itemRotations.is_array() && itemRotations.size() > i && ReadRotation(itemRotations[i], rotation)) object->GetTransform()->SetRotation(rotation);
                }
            }
            if (Online::SpectateAudioSource(id)) {
                ::GameObject* indicator = ghost.parts[15].Get();
                if (!indicator) { indicator = MakeMarker(0.045f, Color(0.12f, 0.95f, 0.25f, 1.0f)); ghost.parts[15].Set(indicator); }
                if (indicator && indicator->Alive()) indicator->GetTransform()->SetPosition(positions[1] + Vector3(0.0f, 0.25f, 0.0f));
            } else ghost.parts[15].Destroy();
        }
    }
    void SetEnabled(bool enabled) {
        Online::SetSpectateWatching(enabled);
        if (!enabled) { ClearCamera(); HideGhosts(); Runtime::Notify("Spectate", "Spectating stopped"); }
        else { cameraAttempted = false; Runtime::Notify("Spectate", "3D spectating enabled. Camera indicator is visible in-world."); }
    }
    void SpawnItem(const std::string& item) {
        if (item.empty() || item.size() > 96 || !std::all_of(item.begin(), item.end(), [](unsigned char c) { return c < 128 && (std::isalnum(c) || c == '_'); })) return;
        NetPlayer* local = NetPlayer::Local();
        ::Transform* head = local ? local->Part("headFollower") : nullptr;
        if (!head || !head->Alive()) { Runtime::Notify("Spectate", "Join a room before spawning an item"); return; }
        const bool cameraItem = item == "item_disposable_camera";
        if (cameraItem && !Online::SpectateSharing()) { Runtime::Notify("Spectate", "Enable 3D sharing before spawning the Spectate camera"); return; }
        if (cameraItem) ClearCamera();
        const Vector3 position = head->GetPosition() + head->GetForward() * 1.2f;
        auto* spawned = reinterpret_cast<::Component*>(Game::SpawnItem(item, position, head->GetRotation()));
        if (!spawned || !spawned->Alive()) { Runtime::Notify("Spectate", "Could not spawn " + item); return; }
        if (cameraItem) { camera.Set(spawned); cameraAttempted = true; SecureCamera(spawned); }
    }
    void Tick() {
        if (!Online::Connected()) { ClearCamera(); HideGhosts(); return; }
        if (!Online::SpectateWatching()) { ClearCamera(); HideGhosts(); return; }
        if (Online::SpectateSharing()) UpdateCamera();
        else ClearCamera();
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