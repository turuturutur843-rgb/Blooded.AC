#include "PetShow.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Motion.hpp"
#include "Pace.hpp"
#include "PetWalk.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace BloodedVR::PetShow {
    using namespace Game;
    using BNM::Structures::Mono::Array;

    namespace {
        constexpr const char* kTitle = "Show Any Pet";
        constexpr float kRadians = 0.01745329f;

        struct Look {
            int kind = 0;
            int rarity = 0;
            int colour = 0;
            int eyes = 0;
            float size = 1.0f;
            bool operator==(const Look&) const = default;
        };

        struct Chassis {
            Il2CppObject* config = nullptr;
            int idle = 0;
            int walk = 1;
        };

        struct Bounds {
            Vector3 centre;
            Vector3 extents;
        };

        Ref<::GameObject> body;
        Ref<::Component> animator;
        Look look;
        PetWalk<Vector3> walk;
        Pace again;
        Pace floorLook;
        float floor = 0.0f;
        int idleState = 0;
        int walkState = 1;
        int state = -1;
        bool told = false;

        BNM::Method<::Component*>& ChassisMethod() {
            static BNM::Method<::Component*> method = Find("PetSummoner").GetMethod("ResolveChassis", 0);
            return method;
        }

        BNM::Method<void>& Dress() {
            static BNM::Method<void> method = Find("PetSkin").GetMethod("Apply", 6);
            return method;
        }

        BNM::Method<Il2CppObject*>& Sheet() {
            static BNM::Method<Il2CppObject*> method = Find("PetDataSheet").GetMethod("get_instance", 0);
            return method;
        }

        BNM::Method<Il2CppObject*>& DataOf() {
            static BNM::Method<Il2CppObject*> method = Find("PetDataSheet").GetMethod("GetBySpeciesID", 1);
            return method;
        }

        Look Wanted() {
            return {Options::petKind.Int(), Options::petRarity.Int(), Options::petColour.Int() - 1, Options::petEyes.Int(), Options::petSize.Float()};
        }

        std::optional<int> StateOf(Array<Il2CppObject*>* list, const char* name) {
            static BNM::Field<int> number = Find("PetBehaviour").GetField("_locomotionState");
            const auto type = Find(name);
            for (std::size_t i = 0; list && type.IsValid() && number.IsValid() && i < static_cast<std::size_t>(list->GetCapacity()); ++i) {
                Il2CppObject* entry = list->GetData()[i];
                if (entry && entry->klass == type.GetClass()) return number[entry].Get();
            }
            return std::nullopt;
        }

        Chassis ReadChassis() {
            static BNM::Field<Il2CppObject*> config = Find("HatchedPet").GetField("_config");
            static BNM::Field<Array<Il2CppObject*>*> behaviours = Find("PetBrain").GetField("_behaviours");
            Chassis read;
            ::Component* prefab = ChassisMethod()();
            if (!prefab || !prefab->Alive()) return read;
            if (::Component* pet = prefab->GetComponentInChildren(Find("HatchedPet").GetMonoType(), true)) read.config = config[pet].Get();
            if (::Component* brain = prefab->GetComponentInChildren(Find("PetBrain").GetMonoType(), true); brain && behaviours.IsValid()) {
                Array<Il2CppObject*>* list = behaviours[brain].Get();
                read.idle = StateOf(list, "PetIdleBehaviour").value_or(read.idle);
                read.walk = StateOf(list, "PetFollowBehaviour").value_or(read.walk);
            }
            return read;
        }

        int Colour(Il2CppObject* data, const Look& wanted) {
            static BNM::Method<Il2CppObject*> variant = Find("PetData").GetMethod("GetVariant", 1);
            static BNM::Field<Array<Il2CppObject*>*> materials = Find("PetRarityVariant").GetField("materials");
            Il2CppObject* found = variant.IsValid() && materials.IsValid() ? variant[data](static_cast<std::uint8_t>(wanted.rarity)) : nullptr;
            Array<Il2CppObject*>* list = found ? materials[found].Get() : nullptr;
            const int count = list ? static_cast<int>(list->GetCapacity()) : 0;
            return count > 0 ? wanted.colour % count : 0;
        }

        void Fit(::GameObject* made, ::Component* view, float size) {
            constexpr float kTall = 0.28f;
            constexpr float kSmallest = 0.01f;
            static BNM::Method<::Component*> skin = Find("PetView").GetMethod("get_bodyRenderer", 0);
            static BNM::Method<Bounds> measure = ::Renderer::GetClass().GetMethod("get_bounds", 0);
            ::Component* renderer = skin[view]();
            const float tall = renderer && renderer->Alive() ? measure[renderer]().extents.y * 2.0f : 0.0f;
            if (tall > kSmallest) made->GetTransform()->SetLocalScale(made->GetTransform()->GetLocalScale() * (kTall / tall * size));
        }

        void Watch(::Component* view) {
            static BNM::Method<::Component*> eyes = Find("PetView").GetMethod("get_eyeLook", 0);
            static BNM::Method<void> target = Find("PetEyeLook").GetMethod("set_target", 1);
            ::Component* gaze = eyes.IsValid() && target.IsValid() ? eyes[view]() : nullptr;
            if (gaze && gaze->Alive()) target[gaze](player->Head());
        }

        void Soften(::GameObject* made) {
            Array<::Component*>* solid = made->GetComponentsInChildren(::Collider::GetType());
            for (std::size_t i = 0; solid && i < static_cast<std::size_t>(solid->GetCapacity()); ++i) ::GameObject::Destroy(solid->GetData()[i]);
        }

        void Remove() {
            body.Destroy();
            animator.Set(nullptr);
            state = -1;
        }

        bool Make(const Look& wanted) {
            static BNM::Field<::GameObject*> prefab = Find("PetData").GetField("viewPrefab");
            static BNM::Method<::Component*> mover = Find("PetView").GetMethod("get_animator", 0);
            Remove();
            Il2CppObject* sheet = Sheet()();
            Il2CppObject* data = sheet ? DataOf()[sheet](static_cast<std::uint8_t>(wanted.kind)) : nullptr;
            ::GameObject* original = data ? prefab[data].Get() : nullptr;
            const Chassis chassis = ReadChassis();
            if (!original || !original->Alive() || !chassis.config) return false;
            auto* made = static_cast<::GameObject*>(::GameObject::Instantiate(original, walk.place, Quaternion()));
            body.Set(made);
            ::Component* view = made->GetTransform()->GetComponentInChildren(Find("PetView").GetMonoType(), true);
            if (!view || !view->Alive()) {
                Remove();
                return false;
            }
            Dress()(view, data, static_cast<std::uint8_t>(wanted.rarity), static_cast<std::uint8_t>(Colour(data, wanted)), static_cast<std::uint8_t>(wanted.eyes), chassis.config);
            Soften(made);
            made->SetActive(true);
            Fit(made, view, wanted.size);
            Watch(view);
            animator.Set(mover[view]());
            idleState = chassis.idle;
            walkState = chassis.walk;
            look = wanted;
            return true;
        }

        void Move(::GameObject* made) {
            static const EngineCall<void(int, int)> set("Animator", "SetInteger");
            static BNM::Method<int> hash = BNM::Class("UnityEngine", "Animator").GetMethod("StringToHash", 1);
            made->GetTransform()->SetPosition(walk.place + Vector3(0.0f, walk.hop, 0.0f));
            made->GetTransform()->SetRotation(Quaternion::LookRotation(Vector3(std::sin(walk.yaw * kRadians), 0.0f, std::cos(walk.yaw * kRadians))));
            const int wanted = walk.walking ? walkState : idleState;
            ::Component* moving = animator.Get();
            if (wanted == state || !moving || !hash.IsValid()) return;
            state = wanted;
            set(moving, hash(BNM::CreateMonoString("locomotion")), wanted);
        }

        void Step() {
            constexpr float kAside = 0.45f;
            constexpr float kAhead = 0.4f;
            constexpr float kUp = 0.3f;
            constexpr float kDeepest = 4.0f;
            constexpr float kHang = 0.5f;
            constexpr double kRetry = 2.0;
            const Vector3 head = player->Head()->GetPosition();
            const Vector3 ahead = Flat(player->Head()->GetForward());
            const Vector3 beside = head + ahead * kAhead + Vector3(ahead.z, 0.0f, -ahead.x) * kAside;
            if (floorLook.Due(0.05) || !walk.placed) {
                RaycastHit hit;
                const Vector3 from = walk.placed ? Vector3(walk.place.x, std::max(head.y, walk.place.y + kUp), walk.place.z) : head;
                floor = FindWall(from, kDown, hit, kDeepest) ? hit.point.y : head.y - kHang;
            }
            walk.Step(head, beside, floor, DeltaTime());
            const Look wanted = Wanted();
            if (!body.Get() || look != wanted) {
                if (!again.Due(body.Get() ? 0.25 : kRetry)) return;
                if (!Make(wanted)) {
                    if (!told) Runtime::Notify(kTitle, "The game has not loaded its pets yet, trying again");
                    told = true;
                    return;
                }
            }
            Move(body.Get());
        }
    }

    void Register() {
        Registry::AddToggle(Category::kPets, kTitle, "Any pet follows you, only on your screen. It is not added to your account", Step, [] {
            walk = {};
            told = false;
        }, Remove).supported = [] { return ChassisMethod().IsValid() && Dress().IsValid() && Sheet().IsValid() && DataOf().IsValid(); };
    }
}
