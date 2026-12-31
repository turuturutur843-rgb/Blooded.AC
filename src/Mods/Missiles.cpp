#include "Missiles.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Hurt.hpp"
#include "Gun.hpp"
#include "LinePool.hpp"
#include "Mods.hpp"
#include "Prefabs.hpp"
#include "Projectiles.hpp"
#include "Rockets.hpp"
#include "Scene.hpp"
#include "SpawnPace.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <list>
#include <string>
#include <utility>
#include <vector>

namespace BloodedVR::Missiles {
    using namespace Game;

    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr float kCone = 0.85f;
        constexpr float kNearMe = 4.0f;
        constexpr float kBlast = 5.0f;
        constexpr float kAvoid = 10.0f;
        constexpr float kBump = 3.0f;
        constexpr float kFuse = 1.0f;
        constexpr float kLook = 4.0f;
        constexpr float kMuzzle = 1.2f;
        constexpr float kSeek = 40.0f;
        constexpr float kSlowestTurn = 3.0f;
        constexpr float kSharpness = 3.5f;
        constexpr double kArc = 0.2;
        constexpr double kGap = 0.08;
        constexpr float kReload = 0.9f;
        const std::string kTitle = "Tracking Missiles";
        const Vector3 kUp(0.0f, 1.0f, 0.0f);

        struct Missile {
            Ref<::Component> rocket;
            Ref<::Component> target;
            Vector3 heading;
            double born = 0.0;
            bool away = false;
        };

        Gun gun;
        LinePool rings;
        std::vector<::Component*> locks;
        std::list<Ref<::Component>> victims;
        std::list<Missile> flying;
        std::vector<Vector3> people;
        std::size_t lockedBefore = 0;
        int volley = 0;
        int fired = 0;
        double nextLaunch = 0.0;
        double nextHint = 0.0;

        void Hint(const std::string& text) {
            const double now = Runtime::Now();
            if (now < nextHint) return;
            nextHint = now + 3.0;
            Runtime::Notify(kTitle, text);
        }

        void FindPeople() {
            people.clear();
            for (NetPlayer* other : Mods::OtherPlayers()) {
                ::Transform* head = other->Part("head");
                if (head && head->Alive()) people.push_back(head->GetPosition());
            }
        }

        bool PlayerNear(Vector3 place, float range) {
            return std::any_of(people.begin(), people.end(), [&](Vector3 person) { return Vector3::Distance(person, place) < range; });
        }

        bool Allowed(::Component* monster, Vector3 centre) {
            return Rockets::Living(monster) && Vector3::Distance(player->Head()->GetPosition(), centre) > kNearMe && !PlayerNear(centre, kBlast);
        }

        bool Blocked(Vector3 from, Vector3 to) {
            const Vector3 path = to - from;
            const float length = path.magnitude();
            RaycastHit wall;
            return length > 0.5f && FindWall(from, path / length, wall, length - 0.4f);
        }

        void FindLocks() {
            const Vector3 from = gun.From();
            const float range = std::min(Options::missileRange.Float(), Options::missileSpeed.Float() * Options::projectileLife.Float() * 0.8f);
            std::vector<std::pair<float, ::Component*>> found;
            for (::Component* monster : Mods::Creatures()) {
                const Vector3 centre = Rockets::Centre(monster);
                const Vector3 path = centre - from;
                const float distance = path.magnitude();
                if (distance > range || distance < 0.1f) continue;
                const float straight = Vector3::Dot(path / distance, gun.Toward());
                if (straight >= kCone && Allowed(monster, centre)) found.emplace_back(straight, monster);
            }
            std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            locks.clear();
            for (const auto& [straight, monster] : found) {
                if (locks.size() >= static_cast<std::size_t>(Options::missileCount.Int())) break;
                if (!Blocked(from, Rockets::Centre(monster))) locks.push_back(monster);
            }
        }

        void DrawLocks() {
            constexpr int kSides = 24;
            const float time = static_cast<float>(Runtime::Now());
            const Vector3 eye = player->Head()->GetPosition();
            rings.Begin();
            for (::Component* monster : locks) {
                const Vector3 centre = Rockets::Centre(monster);
                const Vector3 view = Vector3::Normalize(centre - eye);
                const Vector3 other = std::fabs(view.y) < 0.9f ? kUp : Vector3(1.0f, 0.0f, 0.0f);
                const Vector3 side = Vector3::Normalize(Vector3::Cross(other, view));
                const Vector3 rise = Vector3::Cross(view, side);
                const float radius = 0.6f + 0.08f * std::sin(time * 8.0f);
                const auto at = [&](float angle, float reach) { return centre + (side * std::cos(angle) + rise * std::sin(angle)) * reach; };
                const Color red(1.0f, 0.15f, 0.1f, 1.0f);
                std::vector<Vector3> ring;
                for (int i = 0; i <= kSides; ++i) ring.push_back(at(static_cast<float>(i) * 2.0f * kPi / kSides, radius));
                rings.Draw(ring, red);
                for (int i = 0; i < 4; ++i) {
                    const float angle = time * 2.0f + static_cast<float>(i) * kPi * 0.5f;
                    rings.Draw({at(angle, radius * 0.75f), at(angle, radius * 1.3f)}, red);
                }
            }
            rings.End();
        }

        void Fire(const RaycastHit&) {
            if (volley > 0) return;
            FindPeople();
            FindLocks();
            if (locks.empty()) return Hint("Point at a monster that has no player next to it");
            for (auto& victim : victims) victim.Set(nullptr);
            victims.clear();
            for (::Component* monster : locks) victims.emplace_back().Set(monster);
            volley = Options::missileCount.Int();
            fired = 0;
            nextLaunch = Runtime::Now();
        }

        void Aim() {
            gun.Tick(kReload, Fire, false);
            if (gun.Aiming()) {
                FindPeople();
                FindLocks();
            } else {
                locks.clear();
            }
            if (locks.size() > lockedBefore) Scene::Vibrate(Options::gunHand.Int() == 1, 0.4f, 0.05f);
            lockedBefore = locks.size();
            DrawLocks();
        }

        void PutAway() {
            gun.Hide();
            rings.Clear();
            locks.clear();
            lockedBefore = 0;
            volley = 0;
        }

        ::Component* NextVictim() {
            const std::size_t size = victims.size();
            for (std::size_t i = 0; i < size; ++i) {
                const auto entry = std::next(victims.begin(), static_cast<std::ptrdiff_t>((static_cast<std::size_t>(fired) + i) % size));
                ::Component* monster = entry->Get();
                if (monster && Allowed(monster, Rockets::Centre(monster))) return monster;
            }
            return nullptr;
        }

        Vector3 Fan(Vector3 forward) {
            constexpr float kGolden = 2.3999632f;
            const float wide = Options::missileCount.Int() > 1 ? 0.55f : 0.1f;
            const Vector3 other = std::fabs(forward.y) < 0.9f ? kUp : Vector3(1.0f, 0.0f, 0.0f);
            const Vector3 side = Vector3::Normalize(Vector3::Cross(other, forward));
            const Vector3 rise = Vector3::Cross(forward, side);
            const float angle = kPi * 0.5f + static_cast<float>(fired) * kGolden;
            return Vector3::Normalize(forward + side * (std::cos(angle) * wide) + rise * (std::fabs(std::sin(angle)) * wide));
        }

        void LaunchNext() {
            const double now = Runtime::Now();
            if (volley <= 0 || now < nextLaunch || !SpawnPace::Ready()) return;
            nextLaunch = now + kGap;
            ::Component* victim = NextVictim();
            const Vector3 hand = (Options::gunHand.Int() == 1 ? player->LeftHand() : player->RightHand())->GetPosition();
            const Vector3 forward = victim ? Vector3::Normalize(Rockets::Centre(victim) - hand) : Vector3(0.0f, 0.0f, 1.0f);
            RaycastHit wall;
            if (!victim || FindWall(hand, forward, wall, kMuzzle + 0.3f)) {
                volley = 0;
                return;
            }
            const Vector3 heading = Fan(forward);
            ::Component* rocket = Projectiles::Launch(Options::missileKind.Int(), hand + forward * kMuzzle, heading, Options::missileSpeed.Float());
            if (!rocket) {
                volley = 0;
                return;
            }
            Rockets::Arm(rocket);
            Missile& missile = flying.emplace_back();
            missile.rocket.Set(rocket);
            missile.target.Set(victim);
            missile.heading = heading;
            missile.born = now;
            --volley;
            ++fired;
        }

        Vector3 Turn(Vector3 from, Vector3 to, float most) {
            const float straight = std::clamp(Vector3::Dot(from, to), -1.0f, 1.0f);
            if (std::acos(straight) <= most) return to;
            Vector3 across = to - from * straight;
            if (across.sqrMagnitude() < 0.000001f) across = Vector3::Cross(from, std::fabs(from.y) < 0.9f ? kUp : Vector3(1.0f, 0.0f, 0.0f));
            return Vector3::Normalize(from * std::cos(most) + Vector3::Normalize(across) * std::sin(most));
        }

        ::Component* Another(const Missile& missile, Vector3 place) {
            ::Component* best = nullptr;
            float nearest = kSeek;
            for (::Component* monster : Mods::Creatures()) {
                const Vector3 centre = Rockets::Centre(monster);
                const float distance = Vector3::Distance(place, centre);
                if (distance >= nearest || Vector3::Dot(centre - place, missile.heading) < 0.0f || !Allowed(monster, centre) || Blocked(place, centre)) continue;
                nearest = distance;
                best = monster;
            }
            return best;
        }

        Vector3 Around(Vector3 want, Vector3 normal) {
            Vector3 along = want - normal * Vector3::Dot(want, normal) + normal * 0.4f;
            if (normal.y > -0.5f) along.y += 0.8f;
            return along.sqrMagnitude() > 0.0001f ? Vector3::Normalize(along) : normal;
        }

        Vector3 Past(Vector3 want, Vector3 place) {
            for (const Vector3& person : people) {
                const Vector3 gap = place - person;
                const float distance = gap.magnitude();
                if (distance < 0.01f || distance > kAvoid || Vector3::Dot(gap, want) > 0.0f) continue;
                const Vector3 aside = gap / distance - want * Vector3::Dot(gap / distance, want);
                const Vector3 out = aside.sqrMagnitude() > 0.0001f ? Vector3::Normalize(aside) : kUp;
                want += (out + kUp * 0.3f) * (1.5f * (1.0f - distance / kAvoid));
            }
            return want.sqrMagnitude() > 0.0001f ? Vector3::Normalize(want) : kUp;
        }

        bool Dangerous(Missile& missile, Vector3 place) {
            bool near = false;
            bool facing = false;
            for (const Vector3& person : people) {
                if (Vector3::Distance(person, place) >= kBlast) continue;
                near = true;
                facing = facing || Vector3::Dot(person - place, missile.heading) > 0.0f;
            }
            if (!near) missile.away = true;
            if (!near || missile.away || facing) return near;
            const std::vector<::Component*> monsters = Mods::Creatures();
            return std::any_of(monsters.begin(), monsters.end(), [&](::Component* monster) { return Vector3::Distance(Rockets::Centre(monster), place) < kBump; });
        }

        bool Guide(Missile& missile) {
            ::Component* rocket = missile.rocket.Get();
            if (!rocket || !Prefabs::Mine(rocket)) return false;
            const float speed = Options::missileSpeed.Float();
            const double age = Runtime::Now() - missile.born;
            const Vector3 place = rocket->GetTransform()->GetPosition();
            RaycastHit wall;
            const bool ahead = FindWall(place, missile.heading, wall, std::max(kLook, speed * 0.2f));
            if (Hurt::Active()) {
                Hurt::AtPoint(place, kBlast * Options::hurtRadius.Float());
            } else if (Dangerous(missile, place) || (ahead && wall.distance < kLook && PlayerNear(wall.point, kBlast))) {
                Prefabs::Remove(rocket);
                Hint("A missile was stopped, a player was too close");
                return false;
            }
            ::Component* target = missile.target.Get();
            if (!target || !Allowed(target, Rockets::Centre(target))) {
                target = Another(missile, place);
                missile.target.Set(target);
            }
            if (target) {
                const Vector3 path = Rockets::Centre(target) - place;
                const float distance = path.magnitude();
                if (distance < kFuse && age > kArc) {
                    Rockets::Burst(rocket);
                    return false;
                }
                if (distance > 0.01f && age > kArc) {
                    const Vector3 want = Past(ahead && wall.distance < distance ? Around(path / distance, wall.normal) : path / distance, place);
                    missile.heading = Turn(missile.heading, want, std::max(kSlowestTurn, kSharpness * speed / distance) * DeltaTime());
                }
            }
            Rockets::Fly(rocket, missile.heading * speed);
            return true;
        }

        void Forget(Missile& missile) {
            missile.rocket.Set(nullptr);
            missile.target.Set(nullptr);
        }
    }

    void Tick() {
        if (volley <= 0 && flying.empty()) return;
        try {
            FindPeople();
            LaunchNext();
            for (auto missile = flying.begin(); missile != flying.end();) {
                if (Guide(*missile)) {
                    ++missile;
                    continue;
                }
                Forget(*missile);
                missile = flying.erase(missile);
            }
        } catch (const std::exception& error) {
            volley = 0;
            for (Missile& missile : flying) Forget(missile);
            flying.clear();
            Runtime::Notify("Tracking Missiles stopped", error.what());
        }
    }

    void Register() {
        Registry::AddToggle(Category::kPowers, kTitle, "Grip to lock onto monsters, trigger fires missiles that chase them", Aim, {}, PutAway, kGunNames).supported = [] {
            return Prefabs::CanSpawn() && Rockets::Supported();
        };
    }
}
