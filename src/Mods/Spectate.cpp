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
#include <list>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace BloodedVR::Spectate {
    using namespace Game;
    using nlohmann::json;

    namespace {
        constexpr std::size_t kMaxItems = 8;
        constexpr std::size_t kMaxBones = 48;

        struct AvatarModel {
            Ref<::GameObject> root;
            std::list<Ref<::GameObject>> nodes;
            std::map<std::string, ::Transform*> byPath;
            bool attempted = false;
            bool ready = false;
        };

        struct Ghost {
            std::array<Ref<::GameObject>, 16> parts;
            std::array<Ref<::GameObject>, kMaxItems> itemVisuals;
            std::array<std::string, kMaxItems> itemIds;
            std::array<Ref<::GameObject>, 16> environment;
            std::string environmentSnapshot;
            AvatarModel avatar;
            double seen = 0.0;
        };

        std::map<std::uint32_t, Ghost> ghosts;
        Ref<::Component> camera;
        double nextFrame = 0.0;
        bool cameraAttempted = false;
        double cameraRetryAt = 0.0;
        double nextEnvironmentCapture = 0.0;
        json cachedEnvironment = json::array();
        std::map<std::string, void*> meshAssets;
        std::map<std::string, void*> materialAssets;

        bool ReadVector(const json& value, Vector3& result) {
            if (!value.is_array() || value.size() != 3 ||
                !value[0].is_number() || !value[1].is_number() || !value[2].is_number()) return false;
            result = Vector3(value[0].get<float>(), value[1].get<float>(), value[2].get<float>());
            return std::isfinite(result.x) && std::isfinite(result.y) && std::isfinite(result.z);
        }

        json Vector(const Vector3& value) { return json::array({value.x, value.y, value.z}); }
        json Rotation(const Quaternion& value) { return json::array({value.x, value.y, value.z, value.w}); }

        bool ReadRotation(const json& value, Quaternion& result) {
            if (!value.is_array() || value.size() != 4) return false;
            for (const auto& part : value) {
                if (!part.is_number() || !std::isfinite(part.get<float>())) return false;
            }
            result.x = value[0].get<float>();
            result.y = value[1].get<float>();
            result.z = value[2].get<float>();
            result.w = value[3].get<float>();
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

        ::GameObject* NewObject(const std::string& name) {
            static BNM::Class type("UnityEngine", "GameObject");
            if (!type.IsValid()) return nullptr;
            auto* object = reinterpret_cast<::GameObject*>(type.CreateNewObjectParameters(BNM::CreateMonoString(name)));
            return object && object->Alive() ? object : nullptr;
        }

        std::string PathFromRoot(::Transform* transform, ::Transform* root) {
            if (!transform || !root) return {};
            std::vector<std::string> names;
            ::Transform* current = transform;
            for (int depth = 0; current && current != root && depth < 64; ++depth) {
                std::string name = current->GetName();
                if (name.empty()) name = "Transform";
                names.push_back(std::move(name));
                current = reinterpret_cast<::Transform*>(current->GetParent());
            }
            if (current != root) return {};
            std::string path;
            for (auto it = names.rbegin(); it != names.rend(); ++it) {
                if (!path.empty()) path.push_back('/');
                path += *it;
            }
            return path;
        }

        ::Transform* EnsureAvatarNode(Ghost& ghost, ::Transform* source, ::Transform* sourceRoot) {
            if (!source || !sourceRoot) return nullptr;
            if (source == sourceRoot) {
                ::GameObject* root = ghost.avatar.root.Get();
                return root ? root->GetTransform() : nullptr;
            }

            std::vector<::Transform*> chain;
            ::Transform* current = source;
            for (int depth = 0; current && current != sourceRoot && depth < 64; ++depth) {
                chain.push_back(current);
                current = reinterpret_cast<::Transform*>(current->GetParent());
            }
            if (current != sourceRoot) return nullptr;

            std::string path;
            ::Transform* parent = ghost.avatar.root.Get() ? ghost.avatar.root.Get()->GetTransform() : nullptr;
            for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
                ::Transform* sourceNode = *it;
                const std::string name = sourceNode->GetName().empty() ? "Transform" : sourceNode->GetName();
                if (!path.empty()) path.push_back('/');
                path += name;

                const auto found = ghost.avatar.byPath.find(path);
                if (found != ghost.avatar.byPath.end()) {
                    parent = found->second;
                    continue;
                }

                ::GameObject* node = NewObject("Spectate_" + name);
                if (!node) return nullptr;
                ::Transform* nodeTransform = node->GetTransform();
                if (!nodeTransform) { ::GameObject::Destroy(node); return nullptr; }
                nodeTransform->SetParent(parent, false);
                nodeTransform->SetLocalPosition(sourceNode->GetLocalPosition());
                nodeTransform->SetLocalRotation(sourceNode->GetLocalRotation());
                nodeTransform->SetLocalScale(sourceNode->GetLocalScale());
                ghost.avatar.nodes.emplace_back();
                ghost.avatar.nodes.back().Set(node);
                ghost.avatar.byPath.emplace(path, nodeTransform);
                parent = nodeTransform;
            }
            return parent;
        }

        void CopyRendererMaterials(::Renderer* source, ::Renderer* target) {
            static BNM::Method<BNM::Structures::Mono::Array<::Material*>*> getShared =
                BNM::Class("UnityEngine", "Renderer").GetMethod("get_sharedMaterials", 0);
            static BNM::Method<void> setShared =
                BNM::Class("UnityEngine", "Renderer").GetMethod("set_sharedMaterials", 1);
            if (!source || !target || !getShared.IsValid() || !setShared.IsValid()) return;
            auto* materials = getShared[source]();
            if (materials) setShared[target](materials);
        }

        void BuildAvatarModel(Ghost& ghost) {
            if (ghost.avatar.attempted) return;
            ghost.avatar.attempted = true;

            NetPlayer* local = NetPlayer::Local();
            ::Transform* sourceRoot = local ? local->GetTransform() : nullptr;
            ::GameObject* sourceObject = local ? local->GetGameObject() : nullptr;
            if (!sourceRoot || !sourceObject) return;

            ::GameObject* modelRoot = NewObject("BloodedSpectateAvatar");
            if (!modelRoot) return;
            ghost.avatar.root.Set(modelRoot);
            modelRoot->GetTransform()->SetPosition(sourceRoot->GetPosition());
            modelRoot->GetTransform()->SetRotation(sourceRoot->GetRotation());

            static BNM::Class skinnedType("UnityEngine", "SkinnedMeshRenderer");
            static BNM::Class meshFilterType("UnityEngine", "MeshFilter");
            static BNM::Class meshRendererType("UnityEngine", "MeshRenderer");
            static BNM::Method<void*> getSkinnedMesh = skinnedType.GetMethod("get_sharedMesh", 0);
            static BNM::Method<void> setSkinnedMesh = skinnedType.GetMethod("set_sharedMesh", 1);
            static BNM::Method<void> setRootBone = skinnedType.GetMethod("set_rootBone", 1);
            static BNM::Method<void*> getFilterMesh = meshFilterType.GetMethod("get_sharedMesh", 0);
            static BNM::Method<void> setFilterMesh = meshFilterType.GetMethod("set_sharedMesh", 1);

            if (!skinnedType.IsValid() || !meshFilterType.IsValid() || !meshRendererType.IsValid()) return;

            auto* skinned = sourceObject->GetComponentsInChildren(skinnedType.GetMonoType());
            if (skinned) {
                for (std::size_t i = 0; i < skinned->GetSize(); ++i) {
                    auto* sourceRenderer = reinterpret_cast<::SkinnedMeshRenderer*>(skinned->GetData()[i]);
                    if (!sourceRenderer || !sourceRenderer->Alive()) continue;
                    void* mesh = getSkinnedMesh.IsValid() ? getSkinnedMesh[sourceRenderer]() : nullptr;
                    if (!mesh) continue;

                    ::Transform* sourceTransform = sourceRenderer->GetTransform();
                    ::Transform* targetTransform = EnsureAvatarNode(ghost, sourceTransform, sourceRoot);
                    if (!targetTransform) continue;
                    ::GameObject* targetObject = targetTransform->GetGameObject();
                    if (!targetObject) continue;

                    auto* targetRenderer = reinterpret_cast<::SkinnedMeshRenderer*>(targetObject->AddComponent(skinnedType.GetMonoType()));
                    if (!targetRenderer) continue;
                    if (setSkinnedMesh.IsValid()) setSkinnedMesh[targetRenderer](mesh);
                    CopyRendererMaterials(sourceRenderer, targetRenderer);
                    targetRenderer->SetUpdateWhenOffscreen(true);

                    auto* sourceBones = sourceRenderer->GetBones();
                    std::vector<::Transform*> targetBones;
                    if (sourceBones) {
                        targetBones.reserve(sourceBones->GetSize());
                        for (std::size_t b = 0; b < sourceBones->GetSize(); ++b) {
                            ::Transform* sourceBone = sourceBones->GetData()[b];
                            ::Transform* targetBone = EnsureAvatarNode(ghost, sourceBone, sourceRoot);
                            if (targetBone) targetBones.push_back(targetBone);
                        }
                    }
                    if (!targetBones.empty()) {
                        targetRenderer->SetBones(BNM::Structures::Mono::Array<::Transform*>::Create(targetBones));
                        ::Transform* sourceRootBone = sourceRenderer->GetRootBone();
                        ::Transform* targetRootBone = EnsureAvatarNode(ghost, sourceRootBone, sourceRoot);
                        if (setRootBone.IsValid() && targetRootBone) setRootBone[targetRenderer](targetRootBone);
                    }
                }
            }

            auto* filters = sourceObject->GetComponentsInChildren(meshFilterType.GetMonoType());
            if (filters) {
                for (std::size_t i = 0; i < filters->GetSize(); ++i) {
                    ::Component* sourceFilter = filters->GetData()[i];
                    if (!sourceFilter || !sourceFilter->Alive()) continue;
                    void* mesh = getFilterMesh.IsValid() ? getFilterMesh[sourceFilter]() : nullptr;
                    if (!mesh) continue;

                    ::GameObject* sourceMeshObject = sourceFilter->GetGameObject();
                    auto* sourceRenderer = sourceMeshObject
                        ? reinterpret_cast<::Renderer*>(sourceMeshObject->GetComponent(meshRendererType.GetMonoType()))
                        : nullptr;
                    if (!sourceRenderer || !sourceRenderer->Alive()) continue;

                    ::Transform* sourceTransform = sourceFilter->GetTransform();
                    ::Transform* targetTransform = EnsureAvatarNode(ghost, sourceTransform, sourceRoot);
                    if (!targetTransform) continue;
                    ::GameObject* targetObject = targetTransform->GetGameObject();
                    if (!targetObject) continue;

                    auto* targetFilter = targetObject->AddComponent(meshFilterType.GetMonoType());
                    auto* targetRenderer = reinterpret_cast<::Renderer*>(targetObject->AddComponent(meshRendererType.GetMonoType()));
                    if (!targetFilter || !targetRenderer) continue;
                    if (setFilterMesh.IsValid()) setFilterMesh[targetFilter](mesh);
                    CopyRendererMaterials(sourceRenderer, targetRenderer);
                }
            }

            ghost.avatar.ready = !ghost.avatar.byPath.empty();
        }

        void DestroyGhost(Ghost& ghost) {
            for (auto& item : ghost.itemVisuals) item.Destroy();
            for (auto& environment : ghost.environment) environment.Destroy();
            for (auto& part : ghost.parts) part.Destroy();
            for (auto it = ghost.avatar.nodes.rbegin(); it != ghost.avatar.nodes.rend(); ++it) it->Destroy();
            ghost.avatar.nodes.clear();
            ghost.avatar.root.Destroy();
            ghost.avatar.byPath.clear();
            ghost.avatar.ready = false;
            ghost.itemIds.fill({});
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
            for (auto& entry : ghosts) DestroyGhost(entry.second);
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
            auto* item = reinterpret_cast<::Component*>(Game::SpawnItem("item_flashlight", position, head->GetRotation()));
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

        std::vector<::Transform*> LocalBones(NetPlayer* local) {
            std::vector<::Transform*> result;
            if (!local) return result;
            static BNM::Class skinnedType("UnityEngine", "SkinnedMeshRenderer");
            ::GameObject* root = local->GetGameObject();
            if (!root || !skinnedType.IsValid()) return result;
            auto* renderers = root->GetComponentsInChildren(skinnedType.GetMonoType());
            if (!renderers) return result;
            std::set<std::string> paths;
            ::Transform* sourceRoot = local->GetTransform();
            for (std::size_t i = 0; i < renderers->GetSize(); ++i) {
                auto* renderer = reinterpret_cast<::SkinnedMeshRenderer*>(renderers->GetData()[i]);
                if (!renderer || !renderer->Alive()) continue;
                auto* bones = renderer->GetBones();
                if (!bones) continue;
                for (std::size_t b = 0; b < bones->GetSize() && result.size() < kMaxBones; ++b) {
                    ::Transform* bone = bones->GetData()[b];
                    const std::string path = PathFromRoot(bone, sourceRoot);
                    if (path.empty() || path.size() > 240 || !paths.insert(path).second) continue;
                    result.push_back(bone);
                }
            }
            return result;
        }

        json BoneSnapshot(NetPlayer* local) {
            json bones = json::array();
            ::Transform* root = local ? local->GetTransform() : nullptr;
            for (::Transform* bone : LocalBones(local)) {
                if (!bone || !bone->Alive()) continue;
                const std::string path = PathFromRoot(bone, root);
                if (path.empty()) continue;
                bones.push_back({{"path", path}, {"p", Vector(bone->GetPosition())}, {"r", Rotation(bone->GetRotation())}});
            }
            return bones;
        }

        json CaptureEnvironment(NetPlayer* local) {
            json snapshot = json::array();
            if (!local) return snapshot;

            static BNM::Class meshFilterType("UnityEngine", "MeshFilter");
            static BNM::Class meshRendererType("UnityEngine", "MeshRenderer");
            static BNM::Class grabbableItemType = Game::Find("GrabbableItem");
            static BNM::Class grabbableObjectType = Game::Find("GrabbableObject");
            static BNM::Method<void*> getMesh = meshFilterType.GetMethod("get_sharedMesh", 0);
            static BNM::Method<BNM::Structures::Mono::Array<::Material*>*> getMaterials =
                BNM::Class("UnityEngine", "Renderer").GetMethod("get_sharedMaterials", 0);
            static BNM::Method<BNM::Structures::Mono::String*> getObjectName =
                BNM::Class("UnityEngine", "Object").GetMethod("get_name", 0);

            ::Transform* head = local->Part("headFollower");
            if (!head || !head->Alive()) return snapshot;
            const Vector3 origin = head->GetPosition();
            std::vector<std::pair<float, json>> candidates;

            for (UnityObject* object : Game::Objects(meshFilterType)) {
                auto* filter = reinterpret_cast<::Component*>(object);
                if (!filter || !filter->Alive()) continue;
                if (grabbableItemType.IsValid() && filter->GetComponentInParent(grabbableItemType.GetMonoType(), true)) continue;
                if (grabbableObjectType.IsValid() && filter->GetComponentInParent(grabbableObjectType.GetMonoType(), true)) continue;
                if (filter->GetComponentInParent(NetPlayer::Type().GetMonoType(), true)) continue;

                ::Transform* transform = filter->GetTransform();
                if (!transform || !transform->Alive()) continue;
                const Vector3 position = transform->GetPosition();
                const Vector3 offset = position - origin;
                const float distance = offset.x * offset.x + offset.y * offset.y + offset.z * offset.z;
                if (!std::isfinite(distance) || distance > 36.0f * 36.0f) continue;

                void* mesh = getMesh.IsValid() ? getMesh[filter]() : nullptr;
                if (!mesh || !getObjectName.IsValid()) continue;
                auto* meshName = getObjectName[mesh]();
                if (!meshName) continue;
                const std::string name = meshName->str();
                if (name.empty() || name.size() > 96) continue;

                auto* renderer = reinterpret_cast<::Renderer*>(filter->GetGameObject()->GetComponent(meshRendererType.GetMonoType()));
                json materials = json::array();
                if (renderer && renderer->Alive() && getMaterials.IsValid()) {
                    auto* sourceMaterials = getMaterials[renderer]();
                    if (sourceMaterials) {
                        for (std::size_t i = 0; i < sourceMaterials->GetSize() && materials.size() < 2; ++i) {
                            ::Material* material = sourceMaterials->GetData()[i];
                            if (!material || !material->Alive()) continue;
                            auto* materialName = getObjectName[material]();
                            if (!materialName) continue;
                            const std::string materialText = materialName->str();
                            if (!materialText.empty() && materialText.size() <= 96)
                                materials.push_back(materialText);
                        }
                    }
                }

                json entry = {
                    {"mesh", name}, {"p", Vector(position)}, {"r", Rotation(transform->GetRotation())},
                    {"s", Vector(transform->GetLocalScale())}, {"materials", materials}
                };
                candidates.emplace_back(distance, std::move(entry));
            }

            std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (std::size_t i = 0; i < candidates.size() && snapshot.size() < 16; ++i)
                snapshot.push_back(std::move(candidates[i].second));
            return snapshot;
        }

        void* FindLoadedAsset(const std::string& name, bool material) {
            auto& cache = material ? materialAssets : meshAssets;
            const auto cached = cache.find(name);
            if (cached != cache.end()) return cached->second;

            static BNM::Class meshType("UnityEngine", "Mesh");
            static BNM::Class materialType("UnityEngine", "Material");
            auto* type = material ? materialType.GetMonoType() : meshType.GetMonoType();
            auto* objects = ::Resources::FindObjectsOfTypeAll(type);
            if (!objects) return nullptr;

            static BNM::Method<BNM::Structures::Mono::String*> getObjectName =
                BNM::Class("UnityEngine", "Object").GetMethod("get_name", 0);
            if (!getObjectName.IsValid()) return nullptr;
            for (auto* object : objects->ToVector()) {
                if (!object || !object->Alive()) continue;
                auto* objectName = getObjectName[object]();
                if (objectName && objectName->str() == name) {
                    cache.emplace(name, object);
                    return object;
                }
            }
            return nullptr;
        }

        ::GameObject* SpawnEnvironmentVisual(const json& entry) {
            const std::string meshName = entry.value("mesh", std::string());
            if (meshName.empty()) return nullptr;
            void* mesh = FindLoadedAsset(meshName, false);
            if (!mesh) return nullptr;

            Vector3 position;
            Vector3 scale;
            Quaternion rotation{};
            if (!ReadVector(entry.value("p", json()), position) ||
                !ReadVector(entry.value("s", json()), scale) ||
                !ReadRotation(entry.value("r", json()), rotation)) return nullptr;

            ::GameObject* object = NewObject("SpectateWorld_" + meshName);
            if (!object) return nullptr;
            ::Transform* transform = object->GetTransform();
            transform->SetPosition(position);
            transform->SetRotation(rotation);
            transform->SetLocalScale(scale);

            static BNM::Class meshFilterType("UnityEngine", "MeshFilter");
            static BNM::Class meshRendererType("UnityEngine", "MeshRenderer");
            static BNM::Method<void> setMesh = meshFilterType.GetMethod("set_sharedMesh", 1);
            static BNM::Method<void> setMaterials =
                BNM::Class("UnityEngine", "Renderer").GetMethod("set_sharedMaterials", 1);
            auto* filter = object->AddComponent(meshFilterType.GetMonoType());
            auto* renderer = reinterpret_cast<::Renderer*>(object->AddComponent(meshRendererType.GetMonoType()));
            if (!filter || !renderer || !setMesh.IsValid()) {
                ::GameObject::Destroy(object);
                return nullptr;
            }
            setMesh[filter](mesh);

            std::vector<::Material*> materials;
            const json materialNames = entry.value("materials", json::array());
            if (materialNames.is_array()) for (const auto& materialName : materialNames) {
                if (!materialName.is_string()) continue;
                auto* asset = reinterpret_cast<::Material*>(FindLoadedAsset(materialName.get<std::string>(), true));
                if (asset && asset->Alive()) materials.push_back(asset);
            }
            if (!materials.empty() && setMaterials.IsValid())
                setMaterials[renderer](BNM::Structures::Mono::Array<::Material*>::Create(materials));
            else
                Game::Paint(renderer, Color(0.62f, 0.66f, 0.7f, 1.0f), false);
            return object;
        }

        void DrawEnvironment(Ghost& ghost, const json& frame) {
            const json environment = frame.value("environment", json::array());
            if (!environment.is_array() || environment.size() > ghost.environment.size()) return;
            if (environment.empty()) return;
            const std::string snapshot = environment.dump();
            if (snapshot == ghost.environmentSnapshot) return;

            for (auto& object : ghost.environment) object.Destroy();
            ghost.environmentSnapshot = snapshot;
            for (std::size_t i = 0; i < environment.size(); ++i) {
                if (!environment[i].is_object()) continue;
                ::GameObject* object = SpawnEnvironmentVisual(environment[i]);
                if (object) ghost.environment[i].Set(object);
            }
        }

        void SendLocalFrame() {
            NetPlayer* local = NetPlayer::Local();
            if (!local) return;
            ::Transform* root = local->GetTransform();
            if (!root || !root->Alive()) return;
            ::Transform* head = local->Part("headFollower");
            ::Transform* left = local->Part("leftHandFollower");
            ::Transform* right = local->Part("rightHandFollower");
            if (!head || !head->Alive()) head = root;
            if (!left || !left->Alive()) left = head;
            if (!right || !right->Alive()) right = head;

            json parts = json::array({Vector(root->GetPosition()), Vector(head->GetPosition()), Vector(left->GetPosition()), Vector(right->GetPosition())});
            json rotations = json::array({Rotation(root->GetRotation()), Rotation(head->GetRotation()), Rotation(left->GetRotation()), Rotation(right->GetRotation())});
            json items = json::array();
            json itemRotations = json::array();
            json itemIds = json::array();
            static BNM::Method<BNM::Structures::Mono::String*> getItemId = Game::Find("GrabbableItem").GetMethod("get_itemID", 0);
            for (UnityObject* object : Game::Objects(Game::Find("GrabbableItem"))) {
                auto* item = reinterpret_cast<::Component*>(object);
                if (!item || !item->Alive()) continue;
                ::Transform* transform = item->GetTransform();
                if (!transform || !transform->Alive()) continue;
                auto* itemName = getItemId.IsValid() ? getItemId[item]() : nullptr;
                const std::string id = itemName ? itemName->str() : std::string();
                if (id.empty() || id.size() > 96) continue;
                items.push_back(Vector(transform->GetPosition()));
                itemRotations.push_back(Rotation(transform->GetRotation()));
                itemIds.push_back(id);
                if (items.size() >= kMaxItems) break;
            }

            const double now = Runtime::Now();
            const bool captureEnvironment = now >= nextEnvironmentCapture;
            if (captureEnvironment) {
                cachedEnvironment = CaptureEnvironment(local);
                nextEnvironmentCapture = now + 3.0;
            }
            const Vector3 cameraPosition = head->GetPosition() + head->GetForward() * 0.3f - Vector3(0.0f, 0.08f, 0.0f);
            json frame = {
                {"parts", parts}, {"rotations", rotations},
                {"items", items}, {"item_rotations", itemRotations}, {"item_ids", itemIds},
                {"bones", BoneSnapshot(local)}, {"camera", Vector(cameraPosition)},
                {"scale", local->Scale().value_or(1.0f)}
            };
            if (captureEnvironment && !cachedEnvironment.empty()) frame["environment"] = cachedEnvironment;
            json packet = {{"t", "spectate_frame"}, {"id", local->PlayerID()}, {"name", local->DisplayName()}, {"frame", std::move(frame)}};
            std::string payload = packet.dump(-1, ' ', false, json::error_handler_t::replace);
            json& data = packet["frame"];
            auto shrinkArray = [&](const char* key) {
                while (payload.size() > 22000 && data.contains(key) && data[key].is_array() && !data[key].empty()) {
                    data[key].erase(data[key].size() - 1);
                    payload = packet.dump(-1, ' ', false, json::error_handler_t::replace);
                }
            };
            shrinkArray("environment");
            shrinkArray("bones");
            while (payload.size() > 22000 && data.contains("items") && data["items"].is_array() && !data["items"].empty()) {
                data["items"].erase(data["items"].size() - 1);
                for (const char* key : {"item_ids", "item_rotations"}) {
                    if (data.contains(key) && data[key].is_array() && !data[key].empty())
                        data[key].erase(data[key].size() - 1);
                }
                payload = packet.dump(-1, ' ', false, json::error_handler_t::replace);
            }
            if (payload.size() > 24000) {
                data.erase("environment");
                data.erase("bones");
                data.erase("items");
                data.erase("item_ids");
                data.erase("item_rotations");
                payload = packet.dump(-1, ' ', false, json::error_handler_t::replace);
            }
            Online::SendSpectateFrame(payload);
        }

        void RemoveItemVisual(Ghost& ghost, std::size_t index) {
            if (index >= kMaxItems) return;
            ghost.itemVisuals[index].Destroy();
            ghost.itemIds[index].clear();
            ghost.parts[index + 4].Destroy();
        }

        ::GameObject* SpawnItemVisual(const std::string& id, const Vector3& position, const Quaternion& rotation) {
            static BNM::Method<void*> getPrefab = Game::Find("PrefabGenerator").GetMethod("GetItemPrefab", 1);
            static BNM::Method<::GameObject*> getView = BNM::Class("AnimalCompany", "GrabbableItemPrefab").GetMethod("get_view", 0);
            if (!getPrefab.IsValid() || !getView.IsValid()) return nullptr;
            void* prefab = getPrefab(BNM::CreateMonoString(id));
            if (!prefab) return nullptr;
            ::GameObject* view = getView[prefab]();
            if (!view || !view->Alive()) return nullptr;
            auto* clone = reinterpret_cast<::GameObject*>(::GameObject::Instantiate(view, position, rotation));
            if (!clone || !clone->Alive()) return nullptr;
            clone->SetName("SpectateItem_" + id);
            auto* colliders = clone->GetComponentsInChildren(::Collider::GetType());
            if (colliders) for (::Component* component : colliders->ToVector()) {
                auto* collider = reinterpret_cast<::Collider*>(component);
                if (collider && collider->Alive()) collider->SetEnabled(false);
            }
            auto* bodies = clone->GetComponentsInChildren(::Rigidbody::GetType());
            if (bodies) for (::Component* component : bodies->ToVector()) {
                auto* body = reinterpret_cast<::Rigidbody*>(component);
                if (body && body->Alive()) {
                    body->SetIsKinematic(true);
                    body->SetVelocity(Vector3());
                }
            }
            return clone;
        }

        void DrawItems(Ghost& ghost, const json& frame) {
            const json items = frame.value("items", json::array());
            const json itemRotations = frame.value("item_rotations", json::array());
            const json itemIds = frame.value("item_ids", json::array());
            for (std::size_t i = 0; i < kMaxItems; ++i) {
                if (i >= items.size() || i >= itemIds.size() || !itemIds[i].is_string()) {
                    RemoveItemVisual(ghost, i);
                    continue;
                }

                Vector3 position;
                if (!ReadVector(items[i], position)) continue;
                Quaternion rotation{};
                if (itemRotations.is_array() && itemRotations.size() > i) ReadRotation(itemRotations[i], rotation);
                const std::string id = itemIds[i].get<std::string>();
                if (id.empty() || id.size() > 96 || !std::all_of(id.begin(), id.end(), [](unsigned char c) {
                    return c < 128 && (std::isalnum(c) || c == '_');
                })) {
                    RemoveItemVisual(ghost, i);
                    continue;
                }

                ::GameObject* visual = ghost.itemVisuals[i].Get();
                if (!visual || ghost.itemIds[i] != id) {
                    RemoveItemVisual(ghost, i);
                    visual = SpawnItemVisual(id, position, rotation);
                    if (visual) {
                        ghost.itemVisuals[i].Set(visual);
                        ghost.itemIds[i] = id;
                    }
                }

                if (visual && visual->Alive()) {
                    ::Transform* transform = visual->GetTransform();
                    if (transform) {
                        transform->SetPosition(position);
                        transform->SetRotation(rotation);
                    }
                    ghost.parts[i + 4].Destroy();
                } else {
                    ::GameObject* marker = ghost.parts[i + 4].Get();
                    if (!marker) {
                        marker = MakeMarker(0.07f, Color(0.95f, 0.78f, 0.16f, 0.95f));
                        ghost.parts[i + 4].Set(marker);
                    }
                    if (marker && marker->Alive()) marker->GetTransform()->SetPosition(position);
                }
            }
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

            NetPlayer* local = NetPlayer::Local();
            if (!ghost.avatar.ready && !ghost.avatar.attempted && local) BuildAvatarModel(ghost);
            const bool modelReady = ghost.avatar.ready;
            if (modelReady) {
                Vector3 rootPosition;
                Quaternion rootRotation{};
                if (ReadVector(parts[0], rootPosition) && rotations.is_array() && rotations.size() > 0 &&
                    ReadRotation(rotations[0], rootRotation)) {
                    ::GameObject* root = ghost.avatar.root.Get();
                    if (root && root->Alive()) {
                        ::Transform* transform = root->GetTransform();
                        transform->SetPosition(rootPosition);
                        transform->SetRotation(rootRotation);
                        const float scale = frame.value("scale", 1.0f);
                        if (std::isfinite(scale) && scale >= 0.05f && scale <= 20.0f)
                            transform->SetLocalScale(Vector3(scale, scale, scale));
                    }
                }
                const json bones = frame.value("bones", json::array());
                if (bones.is_array()) for (const auto& bone : bones) {
                    if (!bone.is_object()) continue;
                    const std::string path = bone.value("path", std::string());
                    const auto found = ghost.avatar.byPath.find(path);
                    if (found == ghost.avatar.byPath.end() || !found->second || !found->second->Alive()) continue;
                    Vector3 position;
                    Quaternion rotation{};
                    if (ReadVector(bone.value("p", json()), position) &&
                        ReadRotation(bone.value("r", json()), rotation)) {
                        found->second->SetPosition(position);
                        found->second->SetRotation(rotation);
                    }
                }
            } else {
                const Color bodyColour(0.82f, 0.08f, 0.13f, 0.95f);
                const Color handColour(1.0f, 0.32f, 0.36f, 0.95f);
                std::array<Vector3, 4> positions{};
                for (std::size_t i = 0; i < 4; ++i) {
                    Vector3 position;
                    if (!ReadVector(parts[i], position)) continue;
                    positions[i] = position;
                    ::GameObject* object = ghost.parts[i].Get();
                    if (!object) {
                        object = MakeMarker(i == 1 ? 0.19f : i == 0 ? 0.25f : 0.085f, i < 2 ? bodyColour : handColour);
                        ghost.parts[i].Set(object);
                    }
                    if (object && object->Alive()) {
                        object->GetTransform()->SetPosition(position);
                        Quaternion rotation{};
                        if (rotations.is_array() && rotations.size() > i && ReadRotation(rotations[i], rotation))
                            object->GetTransform()->SetRotation(rotation);
                    }
                }
                PlaceSegment(ghost.parts[12], positions[0], positions[1], 0.13f, bodyColour);
                PlaceSegment(ghost.parts[13], positions[1], positions[2], 0.065f, handColour);
                PlaceSegment(ghost.parts[14], positions[1], positions[3], 0.065f, handColour);
            }

            DrawEnvironment(ghost, frame);
            DrawItems(ghost, frame);
            if (Online::SpectateAudioSource(id)) {
                ::GameObject* indicator = ghost.parts[15].Get();
                if (!indicator) {
                    indicator = MakeMarker(0.045f, Color(0.12f, 0.95f, 0.25f, 1.0f));
                    ghost.parts[15].Set(indicator);
                }
                Vector3 headPosition;
                if (ReadVector(parts[1], headPosition) && indicator && indicator->Alive())
                    indicator->GetTransform()->SetPosition(headPosition + Vector3(0.0f, 0.25f, 0.0f));
            } else ghost.parts[15].Destroy();
        }
    }

    void SetEnabled(bool enabled) {
        Online::SetSpectateWatching(enabled);
        if (!enabled) { HideGhosts(); Runtime::Notify("Spectate", "Spectating stopped"); }
        else { cameraAttempted = false; Runtime::Notify("Spectate", "3D spectating enabled. Shared avatars and item visuals are shown when available."); }
    }

    void SpawnItem(const std::string& item) {
        if (item.empty() || item.size() > 96 || !std::all_of(item.begin(), item.end(), [](unsigned char c) {
            return c < 128 && (std::isalnum(c) || c == '_');
        })) return;
        NetPlayer* local = NetPlayer::Local();
        ::Transform* head = local ? local->Part("headFollower") : nullptr;
        if (!head || !head->Alive()) { Runtime::Notify("Spectate", "Join a room before spawning an item"); return; }
        const bool flashlightItem = item == "item_flashlight";
        if (flashlightItem && !Online::SpectateSharing()) { Runtime::Notify("Spectate", "Enable 3D sharing before spawning the Spectate flashlight"); return; }
        if (flashlightItem) ClearCamera();
        const Vector3 position = head->GetPosition() + head->GetForward() * 1.2f;
        auto* spawned = reinterpret_cast<::Component*>(Game::SpawnItem(item, position, head->GetRotation()));
        if (!spawned || !spawned->Alive()) { Runtime::Notify("Spectate", "Could not spawn " + item); return; }
        if (flashlightItem) { camera.Set(spawned); cameraAttempted = true; SecureCamera(spawned); }
    }

    void Tick() {
        if (!Online::Connected()) { ClearCamera(); HideGhosts(); return; }
        const double now = Runtime::Now();
        if (Online::SpectateSharing()) {
            UpdateCamera();
            if (now >= nextFrame) { nextFrame = now + 0.12; SendLocalFrame(); }
        } else ClearCamera();

        if (!Online::SpectateWatching()) { HideGhosts(); return; }
        std::set<std::uint32_t> seen;
        for (const std::string& frame : Online::SpectateFrames()) {
            const json parsed = json::parse(frame, nullptr, false);
            if (parsed.is_object()) seen.insert(static_cast<std::uint32_t>(parsed.value("id", 0)));
            DrawFrame(frame);
        }
        for (auto it = ghosts.begin(); it != ghosts.end();) {
            if (!seen.contains(it->first) || now - it->second.seen > 2.0) {
                DestroyGhost(it->second);
                it = ghosts.erase(it);
            } else ++it;
        }
    }
}