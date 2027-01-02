#include "Arms.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <algorithm>

namespace BloodedVR::Arms {
    using namespace Game;

    namespace {
        constexpr const char* kReach = "baseMaxArmLength";
        constexpr const char* kHead = "headCollider";
        constexpr float kGrowth = 1.0f;
        constexpr float kMostStretch = 4.0f;
        constexpr float kTiny = 0.001f;
        constexpr int kTracking = 0;
        constexpr int kLeftHand = 7;
        constexpr int kRightHand = 19;

        struct Limb {
            Ref<::Transform> lower;
            Ref<::Transform> hand;
            Vector3 lowerRest;
            Vector3 handRest;
            bool stretched = false;
        };

        Player* owner = nullptr;
        Ref<::Transform> head;
        Limb limbs[2];
        float length = 1.0f;
        float reach = 0.0f;

        void (*oldPose)(void*, Vector3, Quaternion, int, void*) = nullptr;

        Vector3 Lengthen(::Component* driver, Vector3 position) {
            ::Transform* eyes = head.Get();
            ::Transform* hand = driver->GetTransform();
            if (!eyes || hand == eyes || hand->GetParent() != eyes->GetParent()) return position;
            const Vector3 from = eyes->GetLocalPosition();
            return from + (position - from) * length;
        }

        void NewPose(void* driver, Vector3 position, Quaternion rotation, int flags, void* method) {
            if (length > 1.0f) position = Lengthen(static_cast<::Component*>(driver), position);
            oldPose(driver, position, rotation, flags, method);
        }

        void Fit(Limb& limb, ::Component* armature, int bone, ::Transform* target, bool longer) {
            static BNM::Method<::Transform*> find = BNM::Class("AnimalCompany.AvatarSystem", "AvatarArmature").GetMethod("GetBone", 1);
            if (!find.IsValid() || !target || !target->Alive()) return;
            ::Transform* hand = find[armature](bone);
            ::Transform* lower = find[armature](bone - 1);
            ::Transform* upper = find[armature](bone - 2);
            if (!hand || !lower || !upper || !hand->Alive() || !lower->Alive() || !upper->Alive()) return;
            if (limb.hand.Get() != hand || limb.lower.Get() != lower) {
                limb.stretched = false;
                if (!longer) return;
                limb.hand.Set(hand);
                limb.lower.Set(lower);
                limb.handRest = hand->GetLocalPosition();
                limb.lowerRest = lower->GetLocalPosition();
            }
            const Vector3 shoulder = upper->GetPosition();
            const float bodyScale = Vector3::Distance(shoulder, lower->GetPosition()) / std::max(lower->GetLocalPosition().magnitude(), kTiny);
            const float natural = (limb.lowerRest.magnitude() + limb.handRest.magnitude()) * bodyScale;
            const float stretch = longer && natural > kTiny ? std::clamp(Vector3::Distance(shoulder, target->GetPosition()) / natural, 1.0f, kMostStretch) : 1.0f;
            if (stretch == 1.0f && !limb.stretched) return;
            limb.stretched = stretch > 1.0f;
            lower->SetLocalPosition(limb.lowerRest * stretch);
            hand->SetLocalPosition(limb.handRest * stretch);
        }

        void Update() {
            if (owner != player) {
                owner = player;
                reach = player->Get(kReach);
                head.Set(player->Part(kHead)->GetTransform());
                length = 1.0f;
            }
            const float step = kGrowth * DeltaTime();
            length = std::clamp(Options::armLength.Float(), length - step, length + step);
            player->Set(kReach, reach * length);
        }

        void Restore() {
            if (owner && owner == player) player->Set(kReach, reach);
            owner = nullptr;
            length = 1.0f;
        }
    }

    void Stretch(void* view) {
        if (length <= 1.0f && !limbs[0].stretched && !limbs[1].stretched) return;
        static const BNM::Class type = Find("PlayerView");
        static BNM::Field<bool> own = type.GetField("_isLocalPlayer");
        static BNM::Field<int> mode = type.GetField("_mode");
        static BNM::Field<::Component*> avatars = type.GetField("_avatarView");
        static BNM::Field<::Transform*> left = type.GetField("_handTargetLeft");
        static BNM::Field<::Transform*> right = type.GetField("_handTargetRight");
        static BNM::Method<::Component*> skeleton = BNM::Class("AnimalCompany.AvatarSystem", "AvatarView").GetMethod("get_armature", 0);
        if (!own.IsValid() || !mode.IsValid() || !avatars.IsValid() || !left.IsValid() || !right.IsValid() || !skeleton.IsValid() || !own[view]()) return;
        ::Component* avatar = avatars[view]();
        ::Component* armature = avatar && avatar->Alive() ? skeleton[avatar]() : nullptr;
        if (!armature || !armature->Alive()) return;
        const bool longer = length > 1.0f && mode[view]() == kTracking;
        Fit(limbs[0], armature, kLeftHand, left[view](), longer);
        Fit(limbs[1], armature, kRightHand, right[view](), longer);
    }

    void Register() {
        Registry::AddToggle(Category::kSelf, "Long Arms", "Uses the arm length from Yourself Settings", Update, {}, Restore).supported = [] {
            return oldPose && HasField("GorillaLocomotion", kReach) && HasField("GorillaLocomotion", kHead);
        };
    }

    void InstallHooks() {
        const BNM::Class driver("UnityEngine.SpatialTracking", "TrackedPoseDriver");
        const auto pose = driver.IsValid() ? driver.GetMethod("SetLocalTransform", 3) : BNM::MethodBase();
        if (pose.IsValid()) BNM::BasicHook(pose, NewPose, oldPose);
    }
}
