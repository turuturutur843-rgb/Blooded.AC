#include "Rasengan.hpp"
#include "Blast.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Strike.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace BloodedVR::Rasengan {
    using namespace Game;

    namespace {
        constexpr const char* kBallItem = "item_metal_ball";
        constexpr const char* kRingItem = "item_ring_buoy";
        constexpr float kBallWidth = 0.81f;
        constexpr float kRingWidth = 0.72f;
        constexpr int kBlue = 165;
        constexpr int kStrong = 127;
        constexpr int kSpark = 44;
        constexpr int kWind = 188;
        constexpr int kFlash = 191;
        constexpr int kWindUp = 591;
        constexpr int kImpulse = 91;
        constexpr int kSwoosh = 584;
        constexpr float kFull = 0.3f;
        constexpr float kReady = 0.5f;
        constexpr float kThrust = 1.2f;
        constexpr float kPersonal = 0.5f;
        constexpr double kRest = 0.8;

        Cast::Hold trigger;
        Cast::Summon ball;
        std::array<Cast::Summon, 2> rings;
        Pace spark;
        Pace look;
        Pace buzz;
        Cast::Swing swing;
        double rested = 0.0;

        void Vanish() {
            ball.Remove();
            for (Cast::Summon& ring : rings) ring.Remove();
            trigger.on = false;
        }

        void Burst(Vector3 at, Vector3 way) {
            PlayEffect(kWind, at, Scene::Look(way));
            PlayEffect(kFlash, at, Quaternion());
            PlayEffect(kSpark, at, Quaternion());
            PlaySound(kImpulse, at);
            PlaySound(kSwoosh, at);
            Strike::Around(at, 2.5f);
            Blast::Out(at, Options::jutsuRange.Float(), Options::jutsuPower.Float(), 0.9f);
            Scene::Vibrate(false, 1.0f, 0.25f);
            rested = Runtime::Now() + kRest;
            Vanish();
        }

        void Show(Vector3 centre, float width, float time) {
            const Vector3 side(1.0f, 0.0f, 0.0f);
            if (ball.Have(kBallItem, centre, kBlue, kStrong, width / kBallWidth)) {
                ball.prop.Resize(Prop::SizeFor(width / kBallWidth));
                ball.prop.Move(centre, Spin(kUp, time * 20.0f) * Spin(side, time * 13.0f));
            }
            for (std::size_t i = 0; i < rings.size(); ++i) {
                const float turn = static_cast<float>(i) * 1.5708f;
                const float scale = width * 1.12f / kRingWidth;
                if (!rings[i].Have(kRingItem, centre, kBlue, kStrong, scale)) continue;
                rings[i].prop.Resize(Prop::SizeFor(scale));
                rings[i].prop.Move(centre, Spin(kUp, time * 18.0f + turn) * Spin(side, 0.9f + turn * 0.4f));
            }
        }

        void Run() {
            ::Transform* hand = player->RightHand();
            const Vector3 position = hand->GetPosition();
            swing.Step(position);
            if (!trigger.on) {
                if (Runtime::Now() < rested || !trigger.Start()) return;
                PlaySound(kWindUp, position);
            }
            if (trigger.Stop()) {
                Vanish();
                return;
            }
            const float time = trigger.Time();
            const float scale = Cast::BodyScale();
            const float width = kFull * scale * std::clamp(time / 0.7f, 0.2f, 1.0f);
            const Vector3 aim = hand->GetForward();
            const Vector3 centre = position + aim * (0.12f * scale + width * 0.5f);
            if (Others::Nearest(centre) < kPersonal) {
                rested = Runtime::Now() + kRest;
                Vanish();
                return;
            }
            Show(centre, width, time);
            if (spark.Due(0.5) && EffectsFree()) PlayEffect(kSpark, centre, Quaternion());
            if (buzz.Due(0.1)) Scene::Vibrate(false, 0.3f, 0.06f);
            if (time < kReady) return;
            RaycastHit wall;
            const bool thrust = Vector3::Dot(swing.speed, aim) > kThrust;
            if (thrust && FindWall(position, aim, wall, 0.55f * scale)) Burst(wall.point, aim);
            else if (look.Due(0.1) && Strike::Nearest(centre, 1.4f)) Burst(centre, aim);
        }
    }

    void Register() {
        Registry::AddToggle(Category::kJutsus, "Rasengan", "Hold the right trigger for a spinning ball in your hand. Push it into a monster or wall to blast", Run, {}, Vanish,
                            Cast::kTriggerMods).supported = Prop::Supported;
    }
}
