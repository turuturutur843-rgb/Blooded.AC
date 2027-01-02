#include "ItemGuns.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Gun.hpp"
#include "Hurt.hpp"
#include "Loot.hpp"
#include "Mods.hpp"
#include "Prefabs.hpp"
#include "Weapons.hpp"

#include <unordered_map>

namespace BloodedVR::ItemGuns {
    using namespace Game;

    namespace {
        constexpr float kReach = 1.2f;
        constexpr double kCooldown = 0.6;

        Gun deleteGun;
        Gun stealGun;
        Gun launchGun;
        Gun killGun;
        Gun flingGun;

        std::unordered_map<void*, double> deletePending;

        BNM::Class GrabbableType() {
            static const BNM::Class type = Find("GrabbableObject");
            return type;
        }

        BNM::Class NetworkType() {
            static const BNM::Class type("Fusion", "NetworkObject");
            return type;
        }

        bool DeleteSupported() {
            return Prefabs::CanDelete() && NetworkType().IsValid();
        }

        bool StealSupported() {
            return GrabbableType().IsValid()
                   && GrabbableType().GetMethod("Teleport", 1).IsValid()
                   && NetworkType().IsValid()
                   && NetworkType().GetMethod("RequestStateAuthority", 0).IsValid();
        }

        bool LaunchSupported() {
            return Hurt::Supported() || ::Rigidbody::GetClass().IsValid();
        }

        bool KillSupported() {
            return Hurt::KillSupported();
        }

        bool FlingSupported() {
            return Hurt::PushSupported();
        }

        ::Component* NetworkOf(::Component* object) {
            if (!object || !object->Alive()) return nullptr;
            return object->GetComponentInParent(NetworkType().GetMonoType(), true);
        }

        ::Component* FindItem(const RaycastHit& hit) {
            auto* collider = static_cast<::Component*>(hit.GetCollider());
            if (!collider || !collider->Alive()) return nullptr;
            ::Component* grab = collider->GetComponentInParent(GrabbableType().GetMonoType(), true);
            if (grab && grab->Alive()) return grab;
            const auto near = Loot::Loose(hit.point, kReach);
            return near.empty() ? nullptr : near.front();
        }

        NetPlayer* FindPlayer(const RaycastHit& hit) {
            if (!NetPlayer::Type().IsValid()) return nullptr;
            auto* collider = static_cast<::Component*>(hit.GetCollider());
            if (!collider || !collider->Alive()) return nullptr;
            auto* found = collider->GetComponentInParent(NetPlayer::Type().GetMonoType(), true);
            auto* net = reinterpret_cast<NetPlayer*>(found);
            return (net && net->Alive() && !net->IsMine()) ? net : nullptr;
        }

        NetPlayer* NearestPlayer(Vector3 at, float radius) {
            NetPlayer* best = nullptr;
            float closest = radius;
            for (NetPlayer* other : Mods::OtherPlayers()) {
                if (!other || !other->Alive() || other->IsMine()) continue;
                ::Transform* head = other->Part("head");
                if (!head || !head->Alive()) continue;
                const float distance = Vector3::Distance(head->GetPosition(), at);
                if (distance >= closest) continue;
                closest = distance;
                best = other;
            }
            return best;
        }

        ::Rigidbody* BodyOf(::Component* item) {
            if (!item || !item->Alive()) return nullptr;
            return reinterpret_cast<::Rigidbody*>(item->GetComponentInChildren(::Rigidbody::GetType(), true));
        }

        void RequestAuthority(::Component* network) {
            static BNM::Method<void> request = NetworkType().GetMethod("RequestStateAuthority", 0);
            if (network && network->Alive() && request.IsValid()) request[network]();
        }

        bool HasAuthority(::Component* network) {
            static BNM::Method<bool> ours = NetworkType().GetMethod("get_HasStateAuthority", 0);
            return network && network->Alive() && ours.IsValid() && ours[network]();
        }

        void Despawn(::Component* network) {
            static BNM::Method<void> despawn = BNM::Class("Fusion", "NetworkRunner").GetMethod("Despawn", 1);
            Il2CppObject* runner = NetPlayer::Runner();
            if (!runner || !despawn.IsValid()) return;
            despawn[runner](network);
        }

        void ShootDelete(const RaycastHit& hit) {
            const double now = Runtime::Now();
            std::erase_if(deletePending, [now](const auto& entry) { return now > entry.second + 2.0; });
            ::Component* item = FindItem(hit);
            ::Component* network = NetworkOf(item);
            if (!network) {
                Runtime::Notify("Delete Items Gun", "Aim at an item");
                return;
            }
            if (HasAuthority(network)) {
                Despawn(network);
                deletePending.erase(network);
                return;
            }
            const auto found = deletePending.find(network);
            if (found == deletePending.end() || now > found->second + kCooldown) {
                RequestAuthority(network);
                deletePending[network] = now;
            }
            Runtime::Notify("Delete Items Gun", "Taking it from someone, keep aiming");
        }

        void ShootSteal(const RaycastHit& hit) {
            static BNM::Method<void> teleport = GrabbableType().GetMethod("Teleport", {"position"});
            ::Component* item = FindItem(hit);
            if (!item) {
                Runtime::Notify("Steal Item Gun", "Aim at an item");
                return;
            }
            ::Component* network = NetworkOf(item);
            if (network && !HasAuthority(network)) RequestAuthority(network);
            ::Transform* hand = player->RightHand();
            const Vector3 target = hand && hand->Alive() ? hand->GetPosition() : player->Head()->GetPosition();
            if (::Rigidbody* body = BodyOf(item)) body->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
            if (teleport.IsValid()) teleport[item](target);
            else item->GetTransform()->SetPosition(target);
        }

        void ShootLaunch(const RaycastHit& hit) {
            const Vector3 direction = Vector3::Normalize(hit.point - player->Head()->GetPosition() + Vector3(0.0f, 0.5f, 0.0f));
            const float strength = Options::launchForce.Float();
            const Vector3 force = direction * strength;
            if (NetPlayer* target = FindPlayer(hit)) {
                if (Hurt::Ready(target)) Hurt::One(target, hit.point, force);
                return;
            }
            if (NetPlayer* nearby = NearestPlayer(hit.point, kReach)) {
                if (Hurt::Ready(nearby)) {
                    ::Transform* head = nearby->Part("head");
                    const Vector3 point = head && head->Alive() ? head->GetPosition() : hit.point;
                    Hurt::One(nearby, point, force);
                    return;
                }
            }
            ::Component* item = FindItem(hit);
            if (!item) {
                Runtime::Notify("Launch Gun", "Aim at a player or item");
                return;
            }
            ::Component* network = NetworkOf(item);
            if (network && !HasAuthority(network)) RequestAuthority(network);
            if (::Rigidbody* body = BodyOf(item)) body->AddForce(force, ::ForceMode::Impulse);
            else item->GetTransform()->SetPosition(item->GetTransform()->GetPosition() + direction * 0.5f);
        }

        void ShootKill(const RaycastHit& hit) {
            NetPlayer* target = FindPlayer(hit);
            if (!target) {
                Runtime::Notify("Kill Gun", "Aim directly at a player");
                return;
            }
            if (Hurt::Ready(target)) Hurt::Kill(target);
        }

        void ShootFling(const RaycastHit& hit) {
            NetPlayer* target = FindPlayer(hit);
            if (!target) target = NearestPlayer(hit.point, kReach);
            if (!target) {
                Runtime::Notify("Fling Gun", "Aim at a player");
                return;
            }
            ::Transform* head = target->Part("head");
            const Vector3 origin = player->Head()->GetPosition();
            const Vector3 point = head && head->Alive() ? head->GetPosition() : hit.point;
            Vector3 direction = Vector3::Normalize(point - origin + Vector3(0.0f, 0.65f, 0.0f));
            if (direction.sqrMagnitude() < 0.001f) direction = Vector3(0.0f, 1.0f, 0.0f);
            if (Hurt::Ready(target)) Hurt::Push(target, direction * Options::launchForce.Float());
        }
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kWeapons, "Delete Items Gun",
                  "Aim at anyone's item and pull the trigger to despawn it, networked",
                  [] { deleteGun.Tick(kCooldown, ShootDelete); }, {},
                  [] { deleteGun.Hide(); deletePending.clear(); }, kGunNames)
                .supported = DeleteSupported;
        AddToggle(Category::kWeapons, "Steal Item Gun",
                  "Aim at anyone's item and pull the trigger to teleport it into your right hand",
                  [] { stealGun.Tick(kCooldown, ShootSteal); }, {},
                  [] { stealGun.Hide(); }, kGunNames)
                .supported = StealSupported;
        AddToggle(Category::kWeapons, "Launch Gun",
                  "Aim at a player or item and launch it away, scaled by Launch Gun Force",
                  [] { launchGun.Tick(Options::launchRepeat.Float(), ShootLaunch); }, {},
                  [] { launchGun.Hide(); }, kGunNames)
                .supported = LaunchSupported;
        AddToggle(Category::kWeapons, "Kill Gun",
                  "Aim at another player and pull the trigger to eliminate them",
                  [] { killGun.Tick(kCooldown, ShootKill); }, {},
                  [] { killGun.Hide(); }, kGunNames)
                .supported = KillSupported;
        AddToggle(Category::kWeapons, "Fling Gun",
                  "Aim at another player and launch them away using Launch Gun Force",
                  [] { flingGun.Tick(kCooldown, ShootFling); }, {},
                  [] { flingGun.Hide(); }, kGunNames)
                .supported = FlingSupported;
    }
}
