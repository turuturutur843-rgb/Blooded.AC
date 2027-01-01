#include "Chidori.hpp"
#include "Bolt.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Hurt.hpp"
#include "Motion.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "WaterPlan.hpp"

#include <array>

namespace BloodedVR::Chidori {
    using namespace Game;

    namespace {
        constexpr int kSpark = 44;
        constexpr int kCrackle = 718;
        constexpr int kSwoosh = 584;
        constexpr int kThunder = 299;
        constexpr float kReady = 0.35f;
        constexpr double kDashTime = 0.55;

        Cast::Hold trigger;
        std::array<Line, 4> bolts;
        Pace spark;
        Pace crackle;
        Pace hit;
        Pace buzz;
        Vector3 way;
        double dashEnds = 0.0;
        bool dashing = false;
        bool struck = false;
        int index = 0;

        void Hide() {
            for (Line& bolt : bolts) bolt.Hide();
        }

        void Sparks(Vector3 at) {
            const float scale = Cast::BodyScale();
            if (spark.Due(0.15) && EffectsFree()) PlayEffect(kSpark, at, Quaternion());
            if (crackle.Due(0.45)) PlaySound(kCrackle, at);
            if (buzz.Due(0.08)) Scene::Vibrate(false, 0.6f, 0.05f);
            for (Line& bolt : bolts) bolt.Draw(Zigzag(at, at + WaterShapes::Ball(index++) * (0.45f * scale), 0.07f * scale, 7), 0.012f * scale, Color(0.6f, 0.9f, 1.0f, 1.0f), false);
        }

        void EndDash(float speedLeft) {
            dashing = false;
            Hide();
            SetVelocity(Velocity() * speedLeft);
        }

        void Dash(Vector3 hand) {
            RaycastHit wall;
            const bool blocked = FindWall(BodyPosition(), way, wall, 0.9f * Cast::BodyScale());
            if (blocked || Runtime::Now() >= dashEnds) {
                EndDash(blocked ? 0.0f : 0.3f);
                return;
            }
            Sparks(hand);
            SetVelocity(way * Options::chidoriSpeed.Float());
            if (!hit.Due(0.05) || Hurt::AtPoint(hand, 2.0f) == 0 || struck) return;
            struck = true;
            PlaySound(kThunder, hand);
            Scene::Vibrate(false, 1.0f, 0.2f);
        }

        void Run() {
            ::Transform* hand = player->RightHand();
            const Vector3 position = hand->GetPosition() + hand->GetForward() * (0.1f * Cast::BodyScale());
            if (dashing) {
                Dash(position);
                return;
            }
            if (!trigger.on && !trigger.Start()) return;
            if (!trigger.Stop()) {
                Sparks(position);
                return;
            }
            Hide();
            if (trigger.Time() < kReady) return;
            way = Vector3::Normalize(player->Head()->GetForward());
            dashEnds = Runtime::Now() + kDashTime;
            dashing = true;
            struck = false;
            PlaySound(kSwoosh, position);
        }

        void Stop() {
            trigger.on = false;
            dashing = false;
            Hide();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kJutsus, "Chidori", "Hold the right trigger to charge lightning in your hand, then let go to dash forward in a burst of lightning", Run, {}, Stop, Cast::kTriggerMods);
    }
}
