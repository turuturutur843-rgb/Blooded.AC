#include "Prop.hpp"
#include "Core.hpp"
#include "Drive.hpp"
#include "Frozen.hpp"
#include "GrabLock.hpp"
#include "ItemMods.hpp"
#include "Prefabs.hpp"

#include <algorithm>
#include <cmath>
#include <list>

namespace BloodedVR {
    using namespace Game;

    namespace {
        constexpr double kCheckGap = 0.15;
        constexpr double kClaimGap = 0.2;
        constexpr double kSizeGap = 0.05;
        constexpr double kPatience = 5.0;

        struct Leaving {
            Ref<::Component> object;
            double nextTry = 0.0;
            double expires = 0.0;
        };

        std::list<Leaving> leaving;

        BNM::Class ItemType() {
            static BNM::Class type = Find("GrabbableObject");
            return type;
        }
    }

    bool Prop::Supported() { return ItemMods::CanSpawn() && Prefabs::CanDelete() && HasMethod("GrabbableObject", "SetNormalizedScaleModifier", 1); }

    bool Prop::Make(const std::string& id, Vector3 position, int hue, int strength, float wantedSize) {
        if (!Take(ItemMods::SpawnStyled(id, position, Quaternion(), hue, strength, wantedSize))) return false;
        size = wantedSize;
        return true;
    }

    bool Prop::Take(::Component* spawned) {
        object.Set(nullptr);
        item.Set(nullptr);
        body.Set(nullptr);
        if (!spawned) return false;
        object.Set(spawned);
        item.Set(GrabLock::Lockable(spawned));
        auto* rigid = reinterpret_cast<::Rigidbody*>(spawned->GetComponentInChildren(::Rigidbody::GetType(), true));
        if (rigid && rigid->Alive()) body.Set(rigid);
        size = 0.0f;
        mine = false;
        nextCheck = 0.0;
        nextClaim = 0.0;
        nextSize = Runtime::Now() + 0.2;
        return true;
    }

    bool Prop::Move(Vector3 position, Quaternion rotation) {
        ::Component* spawned = object.Get();
        ::Rigidbody* rigid = body.Get();
        if (!spawned || !rigid) return false;
        const double now = Runtime::Now();
        if (now >= nextCheck) {
            nextCheck = now + kCheckGap;
            NoColliders(spawned);
            mine = Prefabs::Mine(spawned);
            if (mine) {
                StopFalling(spawned);
            } else if (now >= nextClaim) {
                nextClaim = now + kClaimGap;
                Prefabs::Reclaim(spawned);
            }
        }
        if (mine) Steer(rigid, position, rotation);
        return mine;
    }

    void Prop::Resize(float wantedSize) {
        static BNM::Method<void> setSize = ItemType().GetMethod("SetNormalizedScaleModifier", 1);
        static BNM::Method<void> sizeChanged = ItemType().GetMethod("HandleScaleChanged", 0);
        ::Component* grabbable = item.Get();
        const double now = Runtime::Now();
        wantedSize = std::clamp(wantedSize, -1.0f, 1.0f);
        if (!grabbable || !mine || now < nextSize || std::fabs(wantedSize - size) < 0.015f || !setSize.IsValid()) return;
        setSize[grabbable](wantedSize);
        if (sizeChanged.IsValid()) sizeChanged[grabbable]();
        size = wantedSize;
        nextSize = now + kSizeGap;
    }

    void Prop::Discard(::Component* spawned) {
        if (!spawned) return;
        Leaving& entry = leaving.emplace_back();
        entry.object.Set(spawned);
        entry.expires = Runtime::Now() + kPatience;
    }

    void Prop::Remove() {
        Discard(object.Get());
        object.Set(nullptr);
        item.Set(nullptr);
        body.Set(nullptr);
        mine = false;
    }

    void Prop::Tick() {
        const double now = Runtime::Now();
        for (auto entry = leaving.begin(); entry != leaving.end();) {
            ::Component* spawned = entry->object.Get();
            const bool mine = spawned && Prefabs::Mine(spawned);
            if (mine) Prefabs::Remove(spawned);
            else if (spawned && now < entry->expires) {
                if (now >= entry->nextTry) {
                    entry->nextTry = now + kClaimGap;
                    Prefabs::Reclaim(spawned);
                }
                ++entry;
                continue;
            }
            entry->object.Set(nullptr);
            entry = leaving.erase(entry);
        }
    }
}
