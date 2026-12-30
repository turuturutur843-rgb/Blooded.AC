#include "KiBlasts.hpp"
#include "Blast.hpp"
#include "Categories.hpp"
#include "Ki.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Strike.hpp"

#include <array>

namespace BloodedVR::KiBlasts {
    using namespace Game;

    namespace {
        constexpr int kShoot = 707;
        constexpr int kHit = 172;
        constexpr float kWidth = 0.22f;
        constexpr float kSpeed = 22.0f;
        constexpr float kNear = 0.9f;
        constexpr double kGap = 0.2;
        constexpr double kLongest = 2.0;
        constexpr std::size_t kMost = 10;

        struct Shot {
            Cast::Summon ball;
            Vector3 position;
            Vector3 way;
            double fired = 0.0;
            float width = kWidth;
            bool flying = false;
        };

        std::array<Shot, kMost> shots;
        std::array<Pace, 2> pace;
        std::array<bool, 2> held{};

        void End(Shot& shot) {
            shot.ball.Remove();
            shot.flying = false;
        }

        void Burst(Shot& shot) {
            if (EffectsFree()) PlayEffect(Ki::kSpark, shot.position, Quaternion());
            PlaySound(kHit, shot.position);
            Strike::Around(shot.position, Ki::Range(0.3f));
            Blast::Out(shot.position, Ki::Range(0.4f), Options::kiPower.Float() * 0.7f);
            End(shot);
        }

        void Fire(bool left) {
            for (Shot& shot : shots) {
                if (shot.flying) continue;
                const float scale = Cast::BodyScale();
                ::Transform* hand = Hand(left);
                shot.width = kWidth * scale * SuperSaiyan::Boost();
                shot.way = Vector3::Normalize(hand->GetForward());
                shot.position = hand->GetPosition() + shot.way * (0.12f * scale + shot.width * 0.5f);
                if (Others::Nearest(shot.position) < kNear || !Ki::Show(shot.ball, shot.position, shot.width, Ki::Hue())) return;
                shot.fired = Runtime::Now();
                shot.flying = true;
                PlaySound(kShoot, shot.position);
                Scene::Vibrate(left, 0.5f, 0.05f);
                return;
            }
        }

        void Fly(Shot& shot) {
            const float step = kSpeed * DeltaTime();
            const float radius = shot.width * 0.5f;
            RaycastHit wall;
            if (Others::Ahead(shot.position, shot.way, step + radius + kNear) || Runtime::Now() - shot.fired > kLongest) {
                if (EffectsFree()) PlayEffect(Ki::kSpark, shot.position, Quaternion());
                End(shot);
                return;
            }
            if (FindWall(shot.position, shot.way, wall, step + radius)) {
                shot.position = wall.point + wall.normal * 0.1f;
                Burst(shot);
                return;
            }
            shot.position = shot.position + shot.way * step;
            if (Strike::Nearest(shot.position, 1.1f)) Burst(shot);
            else Ki::Show(shot.ball, shot.position, shot.width, Ki::Hue());
        }

        void Run() {
            for (const bool left : {true, false}) {
                const std::size_t side = left ? 0 : 1;
                const auto trigger = left ? &Buttons::leftTrigger : &Buttons::rightTrigger;
                if (!(input.now.*trigger)) held[side] = false;
                else if (input.Pressed(trigger)) held[side] = Ki::busy == Ki::Move::None && Ki::Pose() == Ki::Move::Blasts && Cast::Free(left);
                if (held[side] && Ki::busy == Ki::Move::None && pace[side].Due(kGap)) Fire(left);
            }
            for (Shot& shot : shots) if (shot.flying) Fly(shot);
        }

        void Stop() {
            for (Shot& shot : shots) End(shot);
            held = {};
        }
    }

    void Register() {
        Registry::AddToggle(Category::kDragonBall, "Ki Blasts", "Press a trigger to shoot energy balls out of that palm, hold it to keep shooting", Run, {}, Stop, Cast::kTriggerMods)
                .supported = Prop::Supported;
    }
}
