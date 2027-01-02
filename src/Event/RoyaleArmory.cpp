#include "RoyaleArmory.hpp"
#include "Core.hpp"
#include "RoyaleMath.hpp"

#include <android/log.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace BloodedVR::Royale {
    using namespace Game;
    using BNM::Structures::Mono::Array;

    namespace {
        constexpr int kLocalOnly = 0;
        constexpr float kHueSteps = 255.0f;
        constexpr float kStrengthSteps = 63.5f;
        constexpr const char* kRocketPart = "Rocket_1";

        BNM::MethodBase Finder() {
            static const BNM::MethodBase method = Find("PrefabGenerator").GetMethod("GetItemPrefab", 1);
            return method;
        }

        BNM::MethodBase Looks() {
            static const BNM::MethodBase method = Find("GrabbableItemPrefab").GetMethod("get_view", 0);
            return method;
        }

        BNM::MethodBase Insides() {
            static const BNM::MethodBase method = Find("GrabbableItemPrefab").GetMethod("get_grabbableItem", 0);
            return method;
        }

        template <typename T>
        T Value(const BNM::Class& type, const char* name, void* object, T other) {
            BNM::Field<T> field = type.GetField(name);
            return field.IsValid() ? field[object].Get() : other;
        }

        bool Hidden(const std::string& name) {
            static const char* const extras[] = {"RayMesh", "RayMesh.001", "Laser", "Beam", "EggRocket_1", "AOTSpear", "RPG_ShoeRocket", "Pickup_Bullets"};
            return name.starts_with("Cube") || std::any_of(std::begin(extras), std::end(extras), [&](const char* extra) { return name == extra; });
        }

        bool Visible(::Transform* part, ::Transform* top) {
            for (::Transform* step = part; step && step != top; step = static_cast<::Transform*>(step->GetParent())) {
                if (!step->GetGameObject()->GetActiveSelf()) return false;
            }
            return true;
        }

        Scene::Pose Inside(::Transform* base, ::Transform* part) {
            static BNM::Method<Vector3> lossy = ::Transform::GetClass().GetMethod("get_lossyScale", 0);
            const Scene::Pose from{base->GetPosition(), base->GetRotation(), lossy[base]().x};
            return from.Local({part->GetPosition(), part->GetRotation(), lossy[part]().x});
        }

        bool Say(const Pin& sound, Vector3 place, float volume) {
            static BNM::Method<void> play = Find("RandomSFX").GetMethod("Play", {"position", "volume", "playMode"});
            auto* clip = static_cast<UnityObject*>(sound.Get());
            if (!clip || !clip->Alive() || !play.IsValid()) return false;
            play[clip](place, volume, kLocalOnly);
            return true;
        }
    }

    bool Armory::Supported() { return Finder().IsValid() && Looks().IsValid() && Insides().IsValid(); }

    ::Transform* Armory::Hand(NetPlayer* owner, bool left) {
        static BNM::Method<Il2CppObject*> hand = NetPlayer::Type().GetMethod("GetHandInteractor", 1);
        static BNM::Method<Il2CppObject*> anchor = Find("HandInteractor").GetMethod("get_itemAnchor", 0);
        static BNM::Field<::Transform*> place = Find("AttachedItemAnchor").GetField("pickupLocation");
        if (!owner || !owner->Alive() || !hand.IsValid() || !anchor.IsValid() || !place.IsValid()) return nullptr;
        Il2CppObject* interactor = hand[owner](left ? 0 : 1);
        Il2CppObject* slot = interactor ? anchor[interactor]() : nullptr;
        ::Transform* spot = slot ? place[slot].Get() : nullptr;
        return spot && spot->Alive() ? spot : nullptr;
    }

    Armory::~Armory() {
        static BNM::Method<void> dispose = Find("ObjectAppearance").GetMethod("Dispose", 0);
        for (auto& [kind, model] : models) {
            for (auto& [rank, made] : model.made) made.Destroy();
        }
        for (Pin& coat : coats) {
            if (dispose.IsValid() && coat.Get()) dispose[coat.Get()]();
        }
    }

    bool Armory::Step() {
        const std::size_t weapons = match.weapons.size();
        if (next < weapons) Read(static_cast<int>(next), match.weapons[next].item);
        else if (next == weapons) Read(kShieldItem, match.shield);
        else if (next == weapons + 1) Read(kHealthItem, match.heal);
        else if (next == weapons + 2) Read(kArrow, "item_arrow");
        else if (next == weapons + 3) Read(kRocket, "item_rpg");
        else return true;
        ++next;
        return false;
    }

    bool Armory::Has(int kind) const {
        const auto found = models.find(kind);
        return found != models.end() && !found->second.parts.empty();
    }

    void Armory::Read(int kind, const std::string& item) {
        BNM::Method<::Component*> find = Finder();
        BNM::Method<::Component*> insides = Insides();
        Model& model = models[kind];
        ::Component* prefab = find(BNM::CreateMonoString(item));
        ::Component* grabbable = prefab && prefab->Alive() ? insides[prefab]() : nullptr;
        if (!grabbable || !grabbable->Alive()) {
            __android_log_print(ANDROID_LOG_WARN, "Blooded.AC", "royale: the game has no %s", item.c_str());
            return;
        }
        ::Transform* base = grabbable->GetTransform();
        ReadParts(model, prefab, base, kind == kRocket);
        ReadUse(model, prefab, grabbable, base);
        __android_log_print(ANDROID_LOG_INFO, "Blooded.AC", "royale: %s has %d parts, barrel %.3f %.3f %.3f", item.c_str(), static_cast<int>(model.parts.size()), model.muzzle.x, model.muzzle.y, model.muzzle.z);
    }

    void Armory::ReadParts(Model& model, ::Component* prefab, ::Transform* base, bool rocket) const {
        static BNM::MonoType* filterType = BNM::Class("UnityEngine", "MeshFilter").GetMonoType();
        static const EngineCall<UnityObject*()> shape("MeshFilter", "get_sharedMesh");
        static const EngineCall<Il2CppObject*()> paints("Renderer", "get_sharedMaterials");
        static const EngineCall<bool()> usable("Renderer", "get_enabled");
        BNM::Method<::GameObject*> looks = Looks();
        ::GameObject* view = looks[prefab]();
        if (!view || !view->Alive()) return;
        Pin held;
        for (::Renderer* renderer : Children<::Renderer>(view, ::Renderer::GetType(), held)) {
            const std::string name = renderer->GetName();
            ::Component* filter = renderer->GetComponent(filterType);
            UnityObject* mesh = filter && filter->Alive() ? shape(filter) : nullptr;
            const bool wanted = rocket ? name == kRocketPart : usable(renderer) && !Hidden(name) && Visible(renderer->GetTransform(), view->GetTransform());
            if (!wanted || !mesh || !mesh->Alive()) continue;
            Part& part = model.parts.emplace_back();
            part.mesh.Set(mesh);
            part.paints.Set(paints(renderer));
            part.pose = Inside(base, renderer->GetTransform());
            if (rocket) part.pose.position = {0.0f, 0.0f, 0.0f};
        }
    }

    void Armory::ReadUse(Model& model, ::Component* prefab, ::Component* grabbable, ::Transform* base) const {
        struct Shape {
            const char* type;
            const char* muzzle;
            const char* shot;
            const char* empty;
            const char* reload;
        };
        static constexpr Shape shapes[] = {
            {"PrecisionRifle", "_barrelTip", nullptr, nullptr, "_sfxChamber"},
            {"Gun", "_barrelTip", "_sfxShoot", "_sfxShootEmpty", "_sfxReload"},
            {"Minigun", "_barrelTip", "_sfxShoot", "_sfxEmpty", "_sfxReload"},
            {"RPG", "_rocketSpawnRoot", nullptr, nullptr, nullptr},
        };
        const auto part = [prefab](const BNM::Class& type) {
            ::Component* found = type.IsValid() ? prefab->GetComponentInChildren(type.GetMonoType(), true) : nullptr;
            return found && found->Alive() ? found : nullptr;
        };
        const auto keep = [](Pin& pin, const BNM::Class& type, const char* field, ::Component* object) {
            UnityObject* sound = field ? Value<UnityObject*>(type, field, object, nullptr) : nullptr;
            if (sound && sound->Alive()) pin.Set(sound);
        };
        bool placed = false;
        for (const Shape& shape : shapes) {
            const BNM::Class type = Find(shape.type);
            ::Component* gun = part(type);
            if (!gun) continue;
            ::Transform* muzzle = Value<::Transform*>(type, shape.muzzle, gun, nullptr);
            if (!placed && muzzle && muzzle->Alive()) {
                model.muzzle = Inside(base, muzzle).position;
                placed = true;
            }
            keep(model.shot, type, shape.shot, gun);
            keep(model.empty, type, shape.empty, gun);
            keep(model.reload, type, shape.reload, gun);
        }
        const BNM::Class bow("AnimalCompany.Weapons", "Crossbow");
        if (::Component* crossbow = part(bow)) {
            model.muzzle = {0.0f, 0.1f, 0.3f};
            keep(model.shot, bow, "_sfxFire", crossbow);
            keep(model.reload, bow, "_sfxLoad", crossbow);
        }
        const BNM::Class item = Find("GrabbableObject");
        const char* const names[] = {"_grabTransformLeft", "_grabTransformRight"};
        for (std::size_t i = 0; i < model.grips.size(); ++i) {
            ::Transform* grip = Value<::Transform*>(item, names[i], grabbable, nullptr);
            if (grip && grip->Alive()) model.grips[i] = Inside(base, grip);
        }
        model.offset = Value<bool>(item, "_useDefaultHandGrabOffsets", grabbable, true);
    }

    void Armory::Build(::GameObject* holder, const Model& model, const Rank* rank) {
        static BNM::MonoType* filterType = BNM::Class("UnityEngine", "MeshFilter").GetMonoType();
        static const EngineCall<void(void*)> shape("MeshFilter", "set_sharedMesh");
        static const EngineCall<void(void*)> paints("Renderer", "set_sharedMaterials");
        static const EngineCall<void(int)> shadows("Renderer", "set_shadowCastingMode");
        static const BNM::Class coatType = Find("ObjectAppearance");
        static BNM::Method<void> hue = coatType.GetMethod("SetColorHue", 1);
        static BNM::Method<void> strength = coatType.GetMethod("SetColorSaturation", 1);
        std::vector<::Renderer*> renderers;
        for (const Part& part : model.parts) {
            ::GameObject* made = NewObject("BloodedVRGunPart");
            ::Transform* place = made->GetTransform();
            place->SetParent(holder->GetTransform(), false);
            place->SetLocalPosition(part.pose.position);
            place->SetLocalRotation(part.pose.rotation);
            place->SetLocalScale({part.pose.scale, part.pose.scale, part.pose.scale});
            shape(made->AddComponent(filterType), part.mesh.Get());
            auto* renderer = reinterpret_cast<::Renderer*>(made->AddComponent(::MeshRenderer::GetType()));
            paints(renderer, part.paints.Get());
            shadows(renderer, 0);
            renderers.push_back(renderer);
        }
        if (!rank || renderers.empty() || !hue.IsValid() || !strength.IsValid()) return;
        Pin list;
        auto* array = BNM::Class("UnityEngine", "Renderer").NewArray<::Renderer*>(renderers.size());
        list.Set(array);
        array->CopyFrom(renderers);
        Il2CppObject* coat = coatType.CreateNewObjectParameters(array);
        if (!coat) return;
        coats.emplace_back().Set(coat);
        hue[coat](static_cast<float>(rank->hue) / kHueSteps);
        strength[coat](static_cast<float>(rank->strength) / kStrengthSteps);
    }

    float Armory::Size(int kind, int rank) const {
        const bool weapon = kind >= 0 && kind < static_cast<int>(match.weapons.size());
        return weapon && rank >= 0 && rank < static_cast<int>(match.ranks.size()) ? match.ranks[static_cast<std::size_t>(rank)].size : 1.0f;
    }

    bool Armory::Make(Piece& piece, int kind, int rank) {
        const auto found = models.find(kind);
        if (found == models.end() || found->second.parts.empty()) return false;
        Model& model = found->second;
        const bool ranked = kind < static_cast<int>(match.weapons.size()) && rank >= 0 && rank < static_cast<int>(match.ranks.size());
        Ref<::GameObject>& original = model.made[ranked ? rank : -1];
        if (!original.Get()) {
            ::GameObject* holder = NewObject("BloodedVRGun");
            original.Set(holder);
            ::GameObject::DontDestroyOnLoad(holder);
            holder->SetActive(false);
            Build(holder, model, ranked ? &match.ranks[static_cast<std::size_t>(rank)] : nullptr);
        }
        auto* made = reinterpret_cast<::GameObject*>(::GameObject::Instantiate(original.Get()));
        piece.Set(made);
        ::GameObject::DontDestroyOnLoad(made);
        const float size = Size(kind, rank);
        piece.Size({size, size, size});
        piece.Show(true);
        return true;
    }

    Vector3 Armory::Muzzle(const Held& gun) const {
        const auto found = models.find(gun.weapon);
        return found == models.end() ? Vector3(0.0f, 0.05f, 0.35f) : found->second.muzzle;
    }

    Scene::Pose Armory::Grip(const Held& gun, bool left) const {
        static BNM::Field<Vector3> offsets[] = {Find("GrabbableObject").GetField("GRAB_POS_OFFSET_LEFT"), Find("GrabbableObject").GetField("GRAB_POS_OFFSET_RIGHT")};
        const float size = Size(gun.weapon, gun.rank);
        const auto found = models.find(gun.weapon);
        if (found == models.end()) return {{0, 0, 0}, {0, 0, 0, 1}, size};
        const std::size_t side = left ? 0 : 1;
        const Scene::Pose& grip = found->second.grips[side];
        const Quaternion turn = Undo(grip.rotation);
        const Vector3 offset = found->second.offset && offsets[side].IsValid() ? offsets[side].Get() : Vector3(0, 0, 0);
        return {offset - Scene::Turn(turn, grip.position * size), turn, size};
    }

    bool Armory::Shot(int weapon, Vector3 place, float volume) const {
        const auto found = models.find(weapon);
        return found != models.end() && Say(found->second.shot, place, volume);
    }

    void Armory::Empty(int weapon, Vector3 place) const {
        const auto found = models.find(weapon);
        if (found != models.end()) Say(found->second.empty, place, 1.0f);
    }

    void Armory::Reload(int weapon, Vector3 place) const {
        const auto found = models.find(weapon);
        if (found != models.end()) Say(found->second.reload, place, 1.0f);
    }
}
