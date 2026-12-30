#include "WaterShapes.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Hook.hpp"
#include "ItemMods.hpp"
#include "Motion.hpp"
#include "Prefabs.hpp"
#include "WaterPlan.hpp"
#include "WaterPump.hpp"
#include "Weapons.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace BloodedVR::WaterShapes {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Water Shapes";
        constexpr const char* kHandGun = "item_water_supersoaker_blue";
        constexpr float kSameSpot = 1.5f;
        constexpr float kGrowTime = 0.6f;
        constexpr float kLead = 8.0f;

        struct Shot {
            Vector3 origin;
            Vector3 velocity;
            int layers = kMapLayers;
        };

        struct Running {
            Shape shape = kWall;
            Place place;
            double starts = 0.0;
            double ends = 0.0;
            int index = 0;
        };

        std::atomic<bool> on{false};
        std::optional<Shot> shot;
        std::optional<Running> running;
        WaterPump::Tap tap;
        int layers = kMapLayers;

        BNM::Class GunType() {
            static BNM::Class type = Find("WaterGun");
            return type;
        }

        void (*oldFire)(void*, Vector3, Vector3, void*) = nullptr;
        void NewFire(void* self, Vector3 origin, Vector3 velocity, void* method) {
            static BNM::Field<int> mask = GunType().GetField("_boltRaycastMask");
            oldFire(self, origin, velocity, method);
            if (!on || !self) return;
            shot = Shot{origin, velocity, mask.IsValid() ? mask[self].Get() : kMapLayers};
        }

        std::optional<Vector3> Floor(Vector3 from, float limit) {
            RaycastHit hit;
            if (!Raycast(from, kDown, hit, limit, layers)) return std::nullopt;
            return hit.point;
        }

        std::optional<Drop> Landing(const Shot& fired) {
            const WaterPump::Landing end = WaterPump::Trace({fired.origin, fired.velocity, 3.0f}, fired.layers);
            if (!end.hit) return std::nullopt;
            Drop landing;
            landing.from = end.point;
            landing.time = end.time;
            if (end.normal.y < 0.5f) landing.from = Floor(end.point + end.normal * 0.6f, 15.0f).value_or(end.point);
            return landing;
        }

        float BodyScale() {
            const float scale = player->Scale();
            return std::isfinite(scale) ? std::clamp(scale, 0.5f, 2.0f) : 1.0f;
        }

        Vector3 Feet(float size) {
            const Vector3 head = player->Head()->GetPosition();
            return Floor(head, 4.0f * size).value_or(head + kDown * size);
        }

        void Start(const Shot& fired) {
            const double now = Runtime::Now();
            const double lasts = Options::waterTime.Float();
            const Shape shape = static_cast<Shape>(Options::waterShape.Int());
            layers = fired.layers;
            Running next;
            next.shape = shape;
            next.starts = now;
            next.place.size = BodyScale();
            const bool again = running && running->shape == shape && now >= running->starts;
            if (Follows(shape)) {
                if (again) next.starts = running->starts;
            } else {
                const std::optional<Drop> landing = Landing(fired);
                if (!landing) return;
                next.place.size = 1.0f;
                next.place.base = landing->from;
                Vector3 ahead = Flat(fired.velocity);
                if (ahead.sqrMagnitude() < 0.5f) ahead = Flat(player->Head()->GetForward());
                if (ahead.sqrMagnitude() < 0.5f) ahead = Vector3(0.0f, 0.0f, 1.0f);
                next.place.across = Vector3(ahead.z, 0.0f, -ahead.x);
                next.starts = again && Vector3::Distance(running->place.base, landing->from) < kSameSpot ? running->starts : now + landing->time;
            }
            if (again) next.index = running->index;
            next.ends = std::max(next.starts, now) + lasts;
            running = next;
        }

        ::Component* HeldGun() {
            if (!Weapons::CanSeeHeldItems()) return nullptr;
            for (const bool left : {true, false}) {
                if (::Component* gun = Weapons::Part(Weapons::HeldItem(left), "WaterGun")) return gun;
            }
            return nullptr;
        }

        void Refill(::Component* gun) {
            static BNM::Method<BNM::Types::byte> left = GunType().GetMethod("get__ammoLeft", 0);
            static BNM::Method<void> setLeft = GunType().GetMethod("set__ammoLeft", 1);
            static BNM::Field<BNM::Types::byte> most = GunType().GetField("_maxAmmo");
            if (!left.IsValid() || !setLeft.IsValid() || !most.IsValid() || !Prefabs::Mine(gun)) return;
            const BNM::Types::byte full = most[static_cast<void*>(gun)].Get();
            if (left[gun]() < full) setLeft[gun](full);
        }

        void Pour() {
            const double now = Runtime::Now();
            if (!running || now < running->starts) return;
            if (now >= running->ends) {
                running.reset();
                return;
            }
            Vector3 lead;
            if (Follows(running->shape)) {
                running->place.size = BodyScale();
                running->place.base = Feet(running->place.size);
                lead = Velocity();
                lead.y = 0.0f;
                const float fast = lead.magnitude();
                if (fast > kLead) lead = lead * (kLead / fast);
            }
            const float grown = std::clamp(static_cast<float>(now - running->starts) / kGrowTime, 0.1f, 1.0f);
            for (int left = tap.Take(PerSecond(running->shape, running->place.size)); left > 0; --left) {
                Drop drop = Next(running->shape, running->index++, grown, running->place);
                drop.speed = drop.speed + lead;
                WaterPump::Send(drop);
            }
        }

        void Tick() {
            if (!NetPlayer::Local()) {
                shot.reset();
                running.reset();
                return;
            }
            ::Component* gun = HeldGun();
            if (gun) Refill(gun);
            if (shot) {
                Start(*shot);
                shot.reset();
            }
            if ((gun || running) && WaterPump::Ready()) Pour();
        }

        void Enable() {
            static bool installed = false;
            if (!installed) {
                installed = true;
                Hook("WaterGun", "FireShot", 2, NewFire, oldFire);
            }
            if (!oldFire) throw std::runtime_error("the water gun code could not be changed");
            on = true;
        }

        void Stop() {
            on = false;
            shot.reset();
            running.reset();
            WaterPump::Rest();
        }

        void GiveGun() {
            const Vector3 spot = player->Head()->GetPosition() + Flat(player->Head()->GetForward()) * 0.6f;
            if (::Component* gun = ItemMods::Spawn(kHandGun, spot, Quaternion())) ItemMods::Hold(gun, true);
        }

        bool Supported() { return HasMethod("WaterGun", "FireShot", 2) && WaterPump::Supported(); }
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kAbilities, kTitle, "Shots from your water gun turn into a wall, dome, fountain or ring of water", Tick, Enable, Stop)
                .supported = Supported;
        AddButton(Category::kAbilities, "Get Super Soaker", "Drops a Super Soaker in front of you to use with Water Shapes", GiveGun).supported = Supported;
    }
}
