#include "WaterBall.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Splash.hpp"
#include "WaterPump.hpp"

#include <algorithm>

namespace BloodedVR::WaterBall {
    using namespace Game;
    using namespace WaterShapes;

    namespace {
        constexpr const char* kItem = "item_metal_ball";
        constexpr float kItemWidth = 0.81f;
        constexpr int kBlue = 170;
        constexpr int kStrong = 127;
        constexpr int kSmallSplash = 160;
        constexpr int kSplashSound = 588;
        constexpr float kSmall = 0.25f;
        constexpr float kSmallest = 0.4f;
        constexpr float kGrowTime = 2.5f;
        constexpr float kPerSecond = 40.0f;
        constexpr float kPersonal = 1.2f;
        constexpr float kLongestFlight = 5.0f;

        enum class Phase { Idle, Growing, Flying };

        Phase phase = Phase::Idle;
        Cast::Hold trigger;
        Cast::Summon ball;
        WaterPump::Tap tap;
        Drop path;
        Vector3 centre;
        Pace look;
        Pace buzz;
        float width = 0.0f;
        float room = 10.0f;
        double thrown = 0.0;
        int index = 0;

        void Vanish() {
            ball.Remove();
            phase = Phase::Idle;
            trigger.on = false;
        }

        void Stop() {
            Vanish();
            WaterPump::Rest();
        }

        void Place() {
            const float turn = static_cast<float>(Runtime::Now() - trigger.since) * 1.5f;
            ball.prop.Resize(Prop::SizeFor(width / kItemWidth));
            ball.prop.Move(centre, Spin(kUp, turn));
        }

        void Burst() {
            Splash::Big(centre, width, Options::ballBlast.Float());
            Vanish();
        }

        void Skin(float radius) {
            const float share = Share(index);
            const Vector3 from = Ball(index++) * radius;
            if (index % 3 == 0) {
                WaterPump::Send(Throw(centre + Ring(share * 2.0f * kHalfTurn, radius + 1.4f), centre, 0.45f));
                return;
            }
            const Vector3 to = Spin(kUp, 1.2f) * from;
            WaterPump::Send(Throw(centre + from, centre + to, 0.3f + 0.1f * radius));
        }

        void Grow() {
            ::Transform* hand = player->RightHand();
            const float scale = Cast::BodyScale();
            if (look.Due(0.2)) {
                RaycastHit hit;
                room = FindWall(hand->GetPosition(), kUp, hit, 4.0f) ? hit.distance - 0.4f : 4.0f;
            }
            const float grown = kSmall + (Options::ballSize.Float() - kSmall) * std::clamp(trigger.Time() / kGrowTime, 0.0f, 1.0f);
            const float free = std::max((Others::Nearest(centre) - 0.6f) * 2.0f, kSmall);
            width = std::max(std::min({grown, room, free}), kSmall);
            const Vector3 wanted = hand->GetPosition() + kUp * (width * 0.5f + 0.25f * scale);
            centre = Vector3::Distance(centre, wanted) > 3.0f ? wanted : centre + (wanted - centre) * Follow(14.0f);
            if (!ball.Have(kItem, centre, kBlue, kStrong, kSmall / kItemWidth)) return;
            Place();
            if (WaterPump::Ready()) for (int left = tap.Take(kPerSecond); left > 0; --left) Skin(width * 0.5f);
            if (buzz.Due(0.15)) Scene::Vibrate(false, 0.15f + 0.15f * width, 0.05f);
        }

        void Launch() {
            constexpr float kAtOnce = 12.0f;
            if (width < kSmallest || !ball.prop.Alive()) {
                PlayEffect(kSmallSplash, centre, Quaternion());
                Vanish();
                return;
            }
            const Vector3 aim = Vector3::Normalize(player->Head()->GetForward() + kUp * 0.15f);
            path = {centre, aim * Options::ballSpeed.Float(), kLongest};
            path.time = WaterPump::Trace(path).time;
            tap.owed = kAtOnce;
            thrown = Runtime::Now();
            phase = Phase::Flying;
            PlaySound(kSplashSound, centre);
        }

        void Fly() {
            const float time = static_cast<float>(Runtime::Now() - thrown);
            const float radius = width * 0.5f;
            const Vector3 next = path.At(time);
            const Vector3 step = next - centre;
            const float length = std::max(step.magnitude(), 0.001f);
            RaycastHit hit;
            if (FindWall(centre, step / length, hit, length + radius * 0.7f) || Others::Ahead(next, step / length, radius + kPersonal) || time > kLongestFlight) {
                Burst();
                return;
            }
            centre = next;
            Place();
            const float left = path.time - time;
            if (left < 0.1f || !WaterPump::Ready()) return;
            for (int drops = tap.Take(kPerSecond, 12.0f); drops > 0; --drops) WaterPump::Send({centre + Ball(index++) * (radius * 1.05f), path.SpeedAt(time), left});
        }

        void Run() {
            if (phase == Phase::Idle) {
                if (!trigger.Start()) return;
                centre = player->RightHand()->GetPosition() + kUp * 0.4f;
                width = kSmall;
                phase = Phase::Growing;
            }
            if (phase == Phase::Flying) {
                if (ball.prop.Alive()) Fly();
                else Vanish();
                return;
            }
            if (trigger.Stop()) Launch();
            else Grow();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kExperimental, "Giant Water Ball", "Hold the right trigger to grow a ball of water, up to 8 times as wide as the biggest gun shot. Let go to throw it", Run,
                            [] { WaterPump::Ready(); }, Stop, Cast::kTriggerMods)
                .supported = [] { return WaterPump::Supported() && Prop::Supported(); };
    }
}
