#include "Orb.hpp"
#include "Core.hpp"
#include "Drive.hpp"
#include "Prop.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace BloodedVR {
    using namespace Game;

    namespace {
        constexpr float kSnapDistance = 4.0f;

        BNM::Class ItemType() {
            static BNM::Class type = Find("GrabbableObject");
            return type;
        }

        void Move(::Rigidbody* body, Vector3 position) {
            static BNM::Method<void> method = ::Rigidbody::GetClass().GetMethod("set_position", 1);
            if (method.IsValid()) method[body](position);
            else body->GetTransform()->SetPosition(position);
        }
    }

    bool Orb::Supported() {
        return (HasMethod("PrefabGenerator", "SpawnItem", 5) || HasMethod("PrefabGenerator", "SpawnItem", 4))
                && HasMethod("GrabbableObject", "set_colorHue", 1) && HasMethod("GrabbableObject", "SetNormalizedScaleModifier", 1);
    }

    void Orb::Forget() {
        object.Set(nullptr);
        item.Set(nullptr);
        body.Set(nullptr);
        hue = -1;
        size = -100.0f;
        nextSize = 0.0;
        nextAuthority = 0.0;
        nextNoclip = 0.0;
    }

    void Orb::Remove() {
        static BNM::Method<void> teleport = ItemType().GetMethod("Teleport", 1);
        const Vector3 away(0.0f, -9999999.0f, 0.0f);
        if (::Component* spawned = object.Get()) {
            if (::Rigidbody* rigid = body.Get()) {
                rigid->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
                rigid->SetUseGravity(false);
                rigid->SetIsKinematic(true);
                Move(rigid, away);
            }
            spawned->GetTransform()->SetPosition(away);
            ::Component* grabbable = item.Get();
            if (grabbable && teleport.IsValid()) teleport[grabbable](away);
            Prop::Discard(spawned);
        }
        Forget();
    }

    bool Orb::Make(Vector3 position) {
        Forget();
        auto* spawned = reinterpret_cast<::Component*>(SpawnItem("item_metal_ball", position, Quaternion()));
        if (!spawned || !spawned->Alive()) return false;
        object.Set(spawned);
        ::Component* grabbable = spawned->GetComponentInChildren(ItemType().GetMonoType(), true);
        if (!grabbable || !grabbable->Alive()) return false;
        item.Set(grabbable);
        auto* rigid = reinterpret_cast<::Rigidbody*>(spawned->GetComponentInChildren(::Rigidbody::GetType(), true));
        if (rigid && rigid->Alive()) {
            body.Set(rigid);
            rigid->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
            rigid->SetUseGravity(false);
        }
        NoColliders(spawned);
        return true;
    }

    void Orb::Style(int wantedHue, float wantedSize) {
        static BNM::Method<void> setHue = ItemType().GetMethod("set_colorHue", 1);
        static BNM::Method<void> setSaturation = ItemType().GetMethod("set_colorSaturation", 1);
        static BNM::Method<void> hueChanged = ItemType().GetMethod("HandleColorHueChanged", 0);
        static BNM::Method<void> saturationChanged = ItemType().GetMethod("HandleColorSaturationChanged", 0);
        static BNM::Method<void> setSize = ItemType().GetMethod("SetNormalizedScaleModifier", 1);
        static BNM::Method<void> sizeChanged = ItemType().GetMethod("HandleScaleChanged", 0);
        ::Component* grabbable = item.Get();
        if (!grabbable) return;
        if (hue != wantedHue) {
            setHue[grabbable](static_cast<BNM::Types::byte>(wantedHue));
            if (setSaturation.IsValid()) setSaturation[grabbable](static_cast<std::int8_t>(127));
            if (hueChanged.IsValid()) hueChanged[grabbable]();
            if (saturationChanged.IsValid()) saturationChanged[grabbable]();
            hue = wantedHue;
        }
        const double now = Runtime::Now();
        wantedSize = std::clamp(wantedSize, -1.0f, 1.0f);
        if (std::abs(wantedSize - size) <= 0.004f || now < nextSize) return;
        setSize[grabbable](wantedSize);
        if (sizeChanged.IsValid()) sizeChanged[grabbable]();
        size = wantedSize;
        nextSize = now + 0.03;
    }

    void Orb::Place(Vector3 position) {
        static BNM::Method<bool> hasAuthority = BNM::Class("Fusion", "NetworkBehaviour").GetMethod("get_HasStateAuthority", 0);
        static BNM::Method<void> request = BNM::Class("Fusion", "NetworkObject").GetMethod("RequestStateAuthority", 0);
        static BNM::Method<void> setKinematic = ItemType().GetMethod("set_defaultIsKinematic", 1);
        static BNM::Method<void> setSpin = ::Rigidbody::GetClass().GetMethod("set_angularVelocity", 1);
        ::Component* spawned = object.Get();
        ::Component* grabbable = item.Get();
        if (!spawned || !grabbable) throw std::runtime_error("a ball was removed by the game");
        const double now = Runtime::Now();
        if (hasAuthority.IsValid() && !hasAuthority[grabbable]() && now >= nextAuthority) {
            nextAuthority = now + 0.2;
            if (request.IsValid()) request[spawned]();
        }
        if (now >= nextNoclip) {
            nextNoclip = now + 0.15;
            NoColliders(spawned);
        }
        ::Rigidbody* rigid = body.Get();
        if (!rigid) {
            spawned->GetTransform()->SetPosition(position);
            return;
        }
        if (setKinematic.IsValid()) setKinematic[grabbable](false);
        rigid->SetIsKinematic(false);
        rigid->SetUseGravity(false);
        const Vector3 path = position - rigid->GetTransform()->GetPosition();
        if (path.magnitude() > kSnapDistance) {
            Move(rigid, position);
            rigid->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
        } else {
            rigid->SetVelocity(path * (1.0f / std::max(DeltaTime(), 0.008f)));
        }
        if (setSpin.IsValid()) setSpin[rigid](Vector3(0.0f, 0.0f, 0.0f));
    }
}
