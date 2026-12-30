#include "Planet.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Core.hpp"
#include "FigureMoves.hpp"
#include "Loot.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "PlanetPlan.hpp"
#include "Prefabs.hpp"
#include "Scene.hpp"
#include "Strike.hpp"
#include "Swarm.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <list>
#include <optional>

namespace BloodedVR::Planet {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Planetary Devastation";
        constexpr const char* kRock = "GiantRockObject";
        constexpr const char* kCore = "item_upsidedown_loot";
        constexpr int kDust = 68;
        constexpr int kVoid = 180;
        constexpr int kCharge = 25;
        constexpr int kRip = 398;
        constexpr int kClash = 399;
        constexpr int kSlam = 400;
        constexpr int kCollapse = 646;
        constexpr float kCoreWidth = 0.24f;
        constexpr float kAway = 12.0f;
        constexpr float kHigh = 13.0f;
        constexpr float kDeep = 60.0f;
        constexpr float kRockHalf = 1.0f;
        constexpr float kShy = 3.5f;
        constexpr float kTouch = 2.5f;
        constexpr float kLeave = 90.0f;
        constexpr float kClimbTime = 2.2f;
        constexpr float kFallSpeed = 5.0f;
        constexpr std::size_t kMostLoot = 14;
        constexpr double kThrowTime = 1.1;
        constexpr double kRockLife = 12.0;
        constexpr double kBreakTime = 0.9;
        constexpr double kLandTime = 8.0;

        enum class Phase { Off, Throwing, Pulling, Breaking, Landing };

        struct Rock {
            Prop prop;
            Vector3 from;
            Vector3 out;
            Vector3 axis;
            double born = 0.0;
            bool landed = false;
        };

        Phase phase = Phase::Off;
        std::array<Cast::Summon, 3> cores;
        std::list<Rock> rocks;
        Swarm loot;
        Pace spawn;
        Pace collect;
        Pace strike;
        Pace dust;
        Pace noise;
        Pace shake;
        Pace look;
        Vector3 hand;
        Vector3 centre;
        Vector3 ground;
        float radius = 0.0f;
        int planned = 0;
        int made = 0;
        int spots = 0;
        double changed = 0.0;

        void Become(Phase next) {
            phase = next;
            changed = Runtime::Now();
        }

        float Since() { return static_cast<float>(Runtime::Now() - changed); }

        void Vanish() {
            for (Cast::Summon& core : cores) core.Remove();
            for (Rock& rock : rocks) rock.prop.Remove();
            rocks.clear();
        }

        void Close() {
            Vanish();
            loot.Release();
            phase = Phase::Off;
        }

        bool Free(Vector3 from, Vector3 spot, float room) {
            const Vector3 path = spot - from;
            const float far = path.magnitude();
            RaycastHit wall;
            if (FindWall(from, path / far, wall, far) || Others::Nearest(spot) < room + kShy) return false;
            for (const Vector3 way : {kUp, kDown, Vector3(1.0f, 0.0f, 0.0f), Vector3(-1.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), Vector3(0.0f, 0.0f, -1.0f)}) {
                if (FindWall(spot, way, wall, room)) return false;
            }
            return true;
        }

        std::optional<Vector3> Sky(float room) {
            const Vector3 head = player->Head()->GetPosition();
            for (const float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f, 2.1f, -2.1f, 3.1f}) {
                const Vector3 spot = head + Spin(kUp, turn) * Figure::Ahead() * kAway + kUp * kHigh;
                if (Free(head, spot, room)) return spot;
            }
            return std::nullopt;
        }

        void ShowCore(Vector3 position, float width) {
            const float time = static_cast<float>(std::fmod(Runtime::Now(), 60.0));
            const Vector3 axes[] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
            for (std::size_t i = 0; i < cores.size(); ++i) {
                if (!cores[i].Have(kCore, position, 0, 0, width / kCoreWidth)) continue;
                cores[i].prop.Resize(Prop::SizeFor(width / kCoreWidth));
                cores[i].prop.Move(position, Spin(axes[i], time * 5.0f + static_cast<float>(i) * 2.1f));
            }
        }

        bool Clear(Vector3 from, Vector3 to) {
            constexpr int kChecks = 8;
            for (int i = 0; i < kChecks; ++i) {
                if (Others::Nearest(PlanetPlan::Climb(from, to, centre, static_cast<float>(i) / kChecks)) < kShy) return false;
            }
            return true;
        }

        std::optional<Vector3> Soil(Vector3 slot) {
            constexpr int kTries = 10;
            for (int i = 0; i < kTries; ++i) {
                const Vector3 spot = PlanetPlan::Spot(spots++);
                RaycastHit floor;
                if (FindWall(centre, Vector3::Normalize(spot), floor, spot.magnitude()) || !FindWall(centre + spot, kDown, floor, kDeep)) continue;
                if (Clear(floor.point + kDown * kRockHalf, slot)) return floor.point;
            }
            return std::nullopt;
        }

        bool AddRock() {
            const Vector3 out = PlanetPlan::Slot(PlanetPlan::Mixed(made, planned), planned);
            const std::optional<Vector3> soil = Soil(centre + out * radius);
            const Vector3 from = soil ? *soil + kDown * kRockHalf : centre + out * (radius * 2.0f);
            Rock& rock = rocks.emplace_back();
            if (!rock.prop.Take(Prefabs::Spawn(kRock, from, Quaternion()))) {
                rocks.pop_back();
                return false;
            }
            rock.from = from;
            rock.out = out;
            rock.axis = PlanetPlan::Slot(made, planned);
            rock.born = Runtime::Now();
            ++made;
            if (soil && dust.Due(0.2)) PlayEffect(kDust, *soil, Quaternion());
            if (soil && noise.Due(0.25)) PlaySound(kRip, *soil);
            return true;
        }

        void Land(Rock& rock, Vector3 position) {
            rock.landed = true;
            if (noise.Due(0.2)) PlaySound(kClash, position);
            if (shake.Due(0.08)) for (const bool left : {true, false}) Scene::Vibrate(left, 0.5f, 0.05f);
        }

        void MoveRocks(float apart) {
            std::erase_if(rocks, [apart](Rock& rock) {
                const float share = std::min(static_cast<float>(Runtime::Now() - rock.born) / kClimbTime, 1.0f);
                const Vector3 slot = centre + rock.out * (radius + 5.0f * apart) + kDown * (2.0f * apart * apart);
                const Vector3 position = PlanetPlan::Climb(rock.from, slot, centre, share);
                if (!rock.prop.Alive() || Others::Nearest(position) < kTouch) {
                    rock.prop.Remove();
                    return true;
                }
                if (share >= 1.0f && !rock.landed) Land(rock, position);
                rock.prop.Move(position, Spin(rock.axis, 4.0f * (share + apart)));
                return false;
            });
        }

        Vector3 Pull(Vector3 position) {
            const Vector3 path = centre - position;
            const float distance = std::max(path.magnitude(), 0.01f);
            const Vector3 inward = path / distance;
            const Vector3 around = Vector3::Cross(kUp, inward);
            const float orbit = radius + 1.8f;
            if (distance > orbit + 1.0f) return Swarm::MissPlayers(position, inward * std::min(3.0f + Since() * 3.0f, 12.0f) + around * 2.0f);
            return around * 3.0f + inward * ((distance - orbit) * 4.0f);
        }

        void Break() {
            Become(Phase::Breaking);
            for (Cast::Summon& core : cores) core.Remove();
            Cloud::Burst(centre, Color(0.45f, 0.38f, 0.32f, 0.9f));
            Cloud::Puff(centre + kUp * radius, Color(0.5f, 0.44f, 0.38f, 0.7f));
            PlaySound(kCollapse, centre);
            PlaySound(kSlam, centre);
            Strike::Around(ground, Options::jutsuRange.Float() * 1.5f);
            for (const bool left : {true, false}) Scene::Vibrate(left, 1.0f, 0.4f);
        }

        void Throw() {
            const float share = std::min(Since() / static_cast<float>(kThrowTime), 1.0f);
            ShowCore(Vector3::Lerp(hand, centre, share * (2.0f - share)), 0.12f + 0.48f * share);
            if (share < 1.0f) return;
            PlayEffect(kVoid, centre, Quaternion());
            Become(Phase::Pulling);
        }

        void Build() {
            ShowCore(centre, 0.6f);
            if (made < planned && spawn.Due(0.09) && SpawnPace::Ready() && !AddRock()) {
                Close();
                return;
            }
            MoveRocks(0.0f);
            if (Loot::Supported()) {
                if (collect.Due(0.5)) loot.Collect(ground, kAway, kMostLoot, [](::Component* item) { return std::any_of(cores.begin(), cores.end(), [item](const Cast::Summon& core) { return core.prop.Is(item); }); });
                loot.Move(Pull);
            }
            if (strike.Due(0.5)) Strike::Around(ground, Options::jutsuRange.Float());
            if (Since() > kRockLife || Others::Nearest(centre) < radius + kTouch) Break();
        }

        void Burst() {
            const float share = Since() / static_cast<float>(kBreakTime);
            MoveRocks(share);
            if (share < 1.0f) return;
            Vanish();
            Become(Phase::Landing);
        }

        void Lower() {
            loot.Move([](Vector3 position) { return Swarm::MissPlayers(position, kDown * kFallSpeed); });
            if (look.Due(0.1)) {
                loot.Keep([](Vector3 position) {
                    RaycastHit floor;
                    return !FindWall(position, kDown, floor, 1.0f);
                });
            }
            if (loot.Empty() || Since() > kLandTime) Close();
        }

        void Run() {
            if (Vector3::Distance(player->Head()->GetPosition(), centre) > kLeave) Close();
            else if (phase == Phase::Throwing) Throw();
            else if (phase == Phase::Pulling) Build();
            else if (phase == Phase::Breaking) Burst();
            else Lower();
        }

        void Press() {
            if (phase == Phase::Pulling) Break();
            if (phase != Phase::Off) return;
            if (!NetPlayer::Local()) {
                Runtime::Notify(kTitle, "Join a room first");
                return;
            }
            planned = Options::planetRocks.Int();
            radius = PlanetPlan::Radius(planned);
            const std::optional<Vector3> spot = Sky(radius + kRockHalf);
            if (!spot) {
                Runtime::Notify(kTitle, "It needs open sky, there is no room here");
                return;
            }
            RaycastHit floor;
            centre = *spot;
            ground = FindWall(centre, kDown, floor, kDeep) ? floor.point : centre + kDown * kHigh;
            hand = player->RightHand()->GetPosition();
            made = 0;
            PlaySound(kCharge, hand);
            Become(Phase::Throwing);
        }
    }

    void Tick() {
        if (phase == Phase::Off) return;
        try {
            Run();
        } catch (const std::exception& error) {
            Close();
            Runtime::Notify("Planetary Devastation stopped", error.what());
        }
    }

    void Register() {
        Registry::AddButton(Category::kJutsus, kTitle, "A black ball tears rocks out of the ground and builds a planet in the sky. Press again to break it", Press)
                .supported = [] { return Prop::Supported() && Prefabs::CanSpawn(); };
    }
}
