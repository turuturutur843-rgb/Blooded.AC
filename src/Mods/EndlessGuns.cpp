#include "EndlessGuns.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "GrabLock.hpp"
#include "ItemLock.hpp"
#include "ItemMods.hpp"
#include "Motion.hpp"
#include "Prefabs.hpp"
#include "Weapons.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <list>
#include <string>

namespace BloodedVR::EndlessGuns {
    using namespace Game;

    namespace {
        enum class Kind { Revolver, Flare };

        constexpr double kCheckGap = 0.15;
        constexpr double kAmmoGap = 1.2;
        constexpr std::size_t kMostGuns = 40;
        constexpr float kReach = 100.0f;
        constexpr int kAmmo = 1;
        constexpr int kSpare = 1;

        struct Gun {
            Ref<::Component> item;
            Ref<::Component> part;
            Kind kind = Kind::Revolver;
            double nextAmmo = 0.0;
        };

        std::list<Gun> guns;
        double nextCheck = 0.0;

        const char* ClassOf(Kind kind) { return kind == Kind::Flare ? "FlareGun" : "Revolver"; }

        int Missing(::Component* gun, Kind kind) {
            if (kind == Kind::Flare) return Weapons::HasFlare(gun) ? 0 : 1;
            const unsigned full = static_cast<unsigned>(Weapons::FullCylinder(gun));
            return std::popcount(full & ~static_cast<unsigned>(Weapons::LoadedBullets(gun)));
        }

        void Fill(::Component* gun, Kind kind) {
            static BNM::Method<void> bullets = Find("Revolver").GetMethod("set_ammoLoaded", 1);
            static BNM::Method<void> flare = Find("FlareGun").GetMethod("set_hasAmmo", 1);
            if (kind == Kind::Flare) flare[gun](true);
            else bullets[gun](static_cast<BNM::Types::byte>(Weapons::FullCylinder(gun)));
        }

        bool InHand(::Component* item) {
            static BNM::Method<bool> attached = Find("GrabbableObject").GetMethod("get_isAttached", 0);
            return attached[item]();
        }

        void SendAmmo(Vector3 position, int count) {
            static BNM::Method<void> spawn = Find("PickupManager").GetMethod("SpawnPickup", {"pickupType", "position", "count", "networked"});
            spawn(kAmmo, position, count, true);
        }

        void Give(const char* id, const char* title, Kind kind) {
            const Vector3 ahead = Flat(player->Head()->GetForward());
            ::Component* item = ItemMods::Spawn(id, player->Head()->GetPosition() + ahead * 0.6f, Quaternion());
            if (!item) return;
            ItemMods::Hold(item, true);
            ItemLock::Share(item);
            ::Component* grabbable = GrabLock::Lockable(item);
            ::Component* part = item->GetComponentInChildren(Find(ClassOf(kind)).GetMonoType(), true);
            if (!grabbable || !part || !part->Alive()) return;
            if (guns.size() >= kMostGuns) guns.pop_front();
            Gun& gun = guns.emplace_back();
            gun.item.Set(grabbable);
            gun.part.Set(part);
            gun.kind = kind;
            Runtime::Notify(title, "Hand it to anyone, it stays loaded while you're near");
        }

        bool Refill(Gun& gun, double now) {
            ::Component* item = gun.item.Get();
            ::Component* part = gun.part.Get();
            if (!item || !part || !Prefabs::Exists(item)) return false;
            const int missing = Missing(part, gun.kind);
            if (missing <= 0) return true;
            if (Prefabs::Mine(item)) {
                Fill(part, gun.kind);
                return true;
            }
            const Vector3 position = part->GetTransform()->GetPosition();
            if (now < gun.nextAmmo || !InHand(item) || Vector3::Distance(position, player->Head()->GetPosition()) > kReach) return true;
            gun.nextAmmo = now + kAmmoGap;
            SendAmmo(position, missing + kSpare);
            return true;
        }

        bool Supported(Kind kind) {
            return ItemMods::CanSpawn() && Prefabs::CanDelete() && HasMethod("PickupManager", "SpawnPickup", 4) && HasMethod("GrabbableObject", "get_isAttached", 0)
                    && (kind == Kind::Flare ? HasMethod("FlareGun", "set_hasAmmo", 1) && HasMethod("FlareGun", "get_hasAmmo", 0)
                                            : HasMethod("Revolver", "set_ammoLoaded", 1) && HasMethod("Revolver", "get_ammoLoaded", 0));
        }
    }

    void Tick() {
        const double now = Runtime::Now();
        if (guns.empty() || now < nextCheck) return;
        nextCheck = now + kCheckGap;
        for (auto gun = guns.begin(); gun != guns.end();) gun = Refill(*gun, now) ? std::next(gun) : guns.erase(gun);
    }

    void Register() {
        using namespace Registry;
        AddButton(Category::kWeapons, "Endless Revolver", "Gives you a revolver that never runs out, for anyone who holds it near you", [] { Give("item_revolver", "Endless Revolver", Kind::Revolver); })
                .supported = [] { return Supported(Kind::Revolver); };
        AddButton(Category::kWeapons, "Endless Flare Gun", "Gives you a flare gun that never runs out, for anyone who holds it near you", [] { Give("item_flaregun", "Endless Flare Gun", Kind::Flare); })
                .supported = [] { return Supported(Kind::Flare); };
    }
}
