#include "Swarm.hpp"
#include "Core.hpp"
#include "Loot.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Prefabs.hpp"

#include <algorithm>
#include <list>

namespace BloodedVR {
    using namespace Game;

    namespace {
        constexpr int kStride = 4;
        constexpr double kClaimGap = 0.3;
        constexpr float kClearance = 1.5f;
        constexpr float kFlight = 25.0f;
        constexpr double kHarmlessTime = 4.0;

        struct Harmless {
            Ref<::Component> item;
            float damage = 0.0f;
            double until = 0.0;
        };

        std::list<Harmless> harmless;

        BNM::Field<float>& HitDamage() {
            static BNM::Field<float> field = Find("GrabbableObject").GetField("_collisionDamageMultiplier");
            return field;
        }

        void MakeHarmless(::Component* item) {
            if (!HitDamage().IsValid()) return;
            const double until = Runtime::Now() + kHarmlessTime;
            for (Harmless& entry : harmless) {
                if (entry.item.Get() != item) continue;
                entry.until = until;
                return;
            }
            auto damage = HitDamage()[static_cast<void*>(item)];
            Harmless& entry = harmless.emplace_back();
            entry.item.Set(item);
            entry.damage = damage.Get();
            entry.until = until;
            damage.Set(0.0f);
        }

        const Vector3* InTheWay(Vector3 position, Vector3 way) {
            constexpr float kPassing = -0.3f;
            for (const Vector3& other : Others::Heads()) {
                const Vector3 path = other - position;
                const float along = Vector3::Dot(path, way);
                if (along < kPassing * path.magnitude() || along > kFlight) continue;
                if ((path - way * std::max(along, 0.0f)).magnitude() < kClearance) return &other;
            }
            return nullptr;
        }
    }

    void Swarm::Tick() {
        const double now = Runtime::Now();
        for (auto entry = harmless.begin(); entry != harmless.end();) {
            ::Component* item = entry->item.Get();
            if (item && now < entry->until) {
                ++entry;
                continue;
            }
            if (item) HitDamage()[static_cast<void*>(item)].Set(entry->damage);
            entry->item.Set(nullptr);
            entry = harmless.erase(entry);
        }
    }

    Vector3 Swarm::MissPlayers(Vector3 position, Vector3 velocity) {
        const float speed = velocity.magnitude();
        if (speed < 0.1f) return velocity;
        const Vector3 way = velocity / speed;
        const Vector3* other = InTheWay(position, way);
        if (!other) return velocity;
        const Vector3 side = Flat(Vector3::Cross(kUp, way));
        for (const Vector3 around : {Flat(position - *other), side, side * -1.0f}) {
            const Vector3 next = Vector3::Normalize(around + kUp * 0.6f);
            if (!InTheWay(position, next)) return next * (speed * 0.5f);
        }
        return kUp * std::min(speed * 0.5f, 2.0f);
    }

    void Swarm::Drop(Caught& entry) {
        ::Rigidbody* body = entry.body.Get();
        if (body && entry.mine) body->SetUseGravity(entry.gravity);
        entry.item.Set(nullptr);
        entry.body.Set(nullptr);
    }

    void Swarm::Check(Caught& entry, ::Component* item) {
        entry.mine = Prefabs::Mine(item);
        const double now = Runtime::Now();
        if (entry.mine || now < entry.nextClaim) return;
        entry.nextClaim = now + kClaimGap;
        Prefabs::Reclaim(item);
    }

    void Swarm::Collect(Vector3 centre, float range, std::size_t most, const Skip& skip) {
        if (caught.size() >= most) return;
        for (::Component* item : Loot::Loose(centre, range)) {
            if (caught.size() >= most) return;
            if (skip && skip(item)) continue;
            if (std::any_of(caught.begin(), caught.end(), [item](const Caught& entry) { return entry.item.Get() == item; })) continue;
            auto* body = reinterpret_cast<::Rigidbody*>(item->GetComponentInChildren(::Rigidbody::GetType(), true));
            if (!body || !body->Alive()) continue;
            const bool mine = Prefabs::Mine(item);
            if (mine && body->GetIsKinematic()) continue;
            Caught& entry = caught.emplace_back();
            entry.item.Set(item);
            entry.body.Set(body);
            entry.gravity = !mine || body->GetUseGravity();
        }
    }

    void Swarm::Move(const Field& velocity) {
        turn = (turn + 1) % kStride;
        int index = 0;
        for (auto entry = caught.begin(); entry != caught.end();) {
            ::Component* item = entry->item.Get();
            ::Rigidbody* body = entry->body.Get();
            const bool check = index++ % kStride == turn;
            if (!item || !body || (check && Loot::Attached(item))) {
                Drop(*entry);
                entry = caught.erase(entry);
                continue;
            }
            if (check) Check(*entry, item);
            if (entry->mine) {
                if (check) {
                    MakeHarmless(item);
                    body->SetIsKinematic(false);
                    body->SetUseGravity(false);
                }
                if (!body->GetIsKinematic()) body->SetVelocity(velocity(item->GetTransform()->GetPosition()));
            }
            ++entry;
        }
    }

    void Swarm::Fling(const Field& velocity) {
        for (Caught& entry : caught) {
            ::Component* item = entry.item.Get();
            ::Rigidbody* body = entry.body.Get();
            if (!item || !body || entry.flung || Loot::Attached(item)) continue;
            Check(entry, item);
            if (!entry.mine) continue;
            entry.flung = true;
            MakeHarmless(item);
            body->SetIsKinematic(false);
            body->SetUseGravity(entry.gravity);
            body->SetVelocity(velocity(item->GetTransform()->GetPosition()));
        }
    }

    void Swarm::Keep(const Inside& inside) {
        for (auto entry = caught.begin(); entry != caught.end();) {
            ::Component* item = entry->item.Get();
            if (item && inside(item->GetTransform()->GetPosition())) {
                ++entry;
                continue;
            }
            Drop(*entry);
            entry = caught.erase(entry);
        }
    }

    void Swarm::Release() {
        for (Caught& entry : caught) Drop(entry);
        caught.clear();
    }
}
