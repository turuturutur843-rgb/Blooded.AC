#include "Fireball.hpp"
#include "Blast.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Core.hpp"
#include "Fire.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Strike.hpp"
#include "WaterPlan.hpp"

#include <algorithm>

namespace BloodedVR::Fireball {
    using namespace Game;

    namespace {
        constexpr const char* kBallItem = "item_metal_ball";
        constexpr float kBallWidth = 0.81f;
        constexpr int kOrange = 14;
        constexpr int kStrong = 127;
        constexpr int kIgnite = 17;
        constexpr int kIgniteLoud = 18;
        constexpr int kBoom = 10;
        constexpr float kSmall = 0.17f;
        constexpr float kLarge = 1.2f;
        constexpr float kGrowTime = 1.5f;
        constexpr float kReady = 0.4f;
        constexpr float kSpeed = 16.0f;
        constexpr float kFlameGap = 1.8f;
        constexpr float kPersonal = 1.5f;
        constexpr double kLongest = 3.0;

        enum class Phase { Idle, Growing, Flying };

        Phase phase = Phase::Idle;
        Cast::Hold trigger;
        Cast::Summon ball;
        Pace buzz;
        Vector3 centre;
        Vector3 way;
        Vector3 lastFlame;
        float width = kSmall;
        double thrown = 0.0;

        void Vanish() {
            ball.Remove();
            trigger.on = false;
            phase = Phase::Idle;
        }

        void Show() {
            const float turn = static_cast<float>(Runtime::Now() - trigger.since) * 6.0f;
            if (!ball.Have(kBallItem, centre, kOrange, kStrong, width / kBallWidth)) return;
            ball.prop.Resize(Prop::SizeFor(width / kBallWidth));
            ball.prop.Move(centre, Spin(kUp, turn) * Spin(Vector3(1.0f, 0.0f, 0.0f), turn * 0.7f));
        }

        void Flame(Vector3 spot, float size, float seconds) {
            if (Fire::Supported() && Others::Nearest(spot) > kPersonal) Fire::Light(spot, size, seconds);
        }

        void Grow() {
            ::Transform* head = player->Head();
            const float scale = Cast::BodyScale();
            const Vector3 aim = head->GetForward();
            RaycastHit wall;
            const float room = FindWall(head->GetPosition(), aim, wall, 2.5f) ? wall.distance - 0.5f * scale : 2.0f;
            const float free = (Others::Nearest(centre) - 0.5f) * 2.0f;
            width = std::max(std::min({(kSmall + (kLarge - kSmall) * std::clamp(trigger.Time() / kGrowTime, 0.0f, 1.0f)) * scale, room, free}), kSmall);
            centre = head->GetPosition() + aim * (0.45f * scale + width * 0.5f) - head->GetUp() * (0.1f * scale + width * 0.45f);
            Show();
            if (buzz.Due(0.12)) for (const bool left : {true, false}) Scene::Vibrate(left, 0.15f + 0.3f * width, 0.05f);
        }

        void Launch() {
            if (trigger.Time() < kReady || !ball.prop.Alive()) {
                Vanish();
                return;
            }
            way = Vector3::Normalize(player->Head()->GetForward());
            thrown = Runtime::Now();
            lastFlame = centre;
            phase = Phase::Flying;
            PlaySound(kIgniteLoud, centre);
        }

        void Burst() {
            constexpr int kFlames = 5;
            const float range = Options::jutsuRange.Float();
            Cloud::Burst(centre, Color(1.0f, 0.35f, 0.05f, 0.9f));
            Cloud::Puff(centre + kUp, Color(0.2f, 0.18f, 0.18f, 0.5f));
            PlaySound(kBoom, centre);
            Strike::Around(centre, range);
            Blast::Out(centre, range, Options::jutsuPower.Float());
            for (int i = 0; i < kFlames; ++i) {
                const Vector3 spot = centre - way * 0.4f + WaterShapes::Ring(static_cast<float>(i) * 2.0f * WaterShapes::kHalfTurn / kFlames, 2.0f, 0.5f);
                RaycastHit ground;
                if (FindWall(spot, kDown, ground, 4.0f)) Flame(ground.point, 1.3f, 6.0f);
            }
            Vanish();
        }

        void Fly() {
            const float step = kSpeed * DeltaTime();
            const float radius = width * 0.5f;
            RaycastHit wall;
            if (FindWall(centre, way, wall, step + radius * 0.8f) || Others::Ahead(centre + way * step, way, radius + kPersonal) || Runtime::Now() - thrown > kLongest) {
                Burst();
                return;
            }
            centre = centre + way * step;
            Show();
            if (Vector3::Distance(centre, lastFlame) < kFlameGap) return;
            lastFlame = centre;
            RaycastHit ground;
            if (FindWall(centre, kDown, ground, 2.0f)) Flame(ground.point, 1.0f, 4.0f);
            else Flame(centre - way * radius, width, 0.8f);
        }

        void Run() {
            if (phase == Phase::Idle) {
                if (!trigger.Start()) return;
                phase = Phase::Growing;
                width = kSmall;
                centre = player->Head()->GetPosition() + player->Head()->GetForward() * 0.6f;
                PlaySound(kIgnite, centre);
            }
            if (phase == Phase::Flying) Fly();
            else if (trigger.Stop()) Launch();
            else Grow();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kJutsus, "Fireball Jutsu", "Hold the right trigger to blow up a fireball in front of your mouth, let go to shoot it where you look", Run, {}, Vanish,
                            Cast::kTriggerMods).supported = Prop::Supported;
    }
}
