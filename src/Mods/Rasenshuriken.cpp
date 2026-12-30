#include "Rasenshuriken.hpp"
#include "Blast.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Core.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Strike.hpp"
#include "Swarm.hpp"
#include "WaterPlan.hpp"

#include <algorithm>

namespace BloodedVR::Rasenshuriken {
    using namespace Game;

    namespace {
        constexpr const char* kBallItem = "item_metal_ball";
        constexpr const char* kBladeItem = "item_steampunk_gear_spikes_big";
        constexpr float kBallWidth = 0.81f;
        constexpr float kBladeWidth = 0.73f;
        constexpr int kBlue = 150;
        constexpr int kPale = 60;
        constexpr int kSpark = 44;
        constexpr int kWind = 188;
        constexpr int kWindUp = 591;
        constexpr int kSwoosh = 584;
        constexpr int kSlash = 182;
        constexpr int kImpulse = 91;
        constexpr float kReady = 0.6f;
        constexpr float kSpeed = 24.0f;
        constexpr float kFarthest = 45.0f;
        constexpr float kPersonal = 3.0f;
        constexpr float kSpin = 22.0f;
        constexpr double kStormTime = 2.0;

        enum class Phase { Idle, Charging, Flying, Storm };

        const Vector3 kHub(0.01f, 0.11f, -0.03f);
        const Quaternion kFlat = Spin(Vector3(0.0f, 0.0f, 1.0f), 1.5708f);

        Phase phase = Phase::Idle;
        Cast::Hold trigger;
        Cast::Summon ball;
        Cast::Summon blade;
        Swarm caught;
        Pace collect;
        Pace hit;
        Pace gust;
        Pace noise;
        Pace buzz;
        Vector3 centre;
        Vector3 way;
        float travelled = 0.0f;
        double changed = 0.0;
        int gusts = 0;

        void Become(Phase next) {
            phase = next;
            changed = Runtime::Now();
        }

        void Vanish() {
            ball.Remove();
            blade.Remove();
            caught.Release();
            trigger.on = false;
            phase = Phase::Idle;
        }

        void Show(float ballWidth, float bladeWidth, Quaternion lean) {
            const float turn = static_cast<float>(Runtime::Now() - trigger.since) * kSpin;
            const float bladeScale = bladeWidth / kBladeWidth;
            if (ball.Have(kBallItem, centre, kBlue, kPale, ballWidth / kBallWidth)) {
                ball.prop.Resize(Prop::SizeFor(ballWidth / kBallWidth));
                ball.prop.Move(centre, Spin(kUp, turn));
            }
            if (blade.Have(kBladeItem, centre, kBlue, kPale, bladeScale)) {
                const Quaternion rotation = lean * Spin(kUp, turn) * kFlat;
                blade.prop.Resize(Prop::SizeFor(bladeScale));
                blade.prop.Move(centre - rotation * (kHub * bladeScale), rotation);
            }
        }

        void Charge() {
            ::Transform* hand = player->RightHand();
            const float scale = Cast::BodyScale();
            const float grown = std::clamp(trigger.Time() / 1.2f, 0.1f, 1.0f);
            const float free = std::max(Others::Nearest(centre) - 0.6f, 0.2f) * 2.0f;
            const Vector3 wanted = hand->GetPosition() + kUp * (0.45f * scale);
            centre = Vector3::Distance(centre, wanted) > 3.0f ? wanted : centre + (wanted - centre) * Follow(18.0f);
            Show(0.35f * grown * scale, std::min(1.4f * grown * scale, free), Quaternion(0.0f, 0.0f, 0.0f, 1.0f));
            if (gust.Due(0.6) && EffectsFree()) PlayEffect(kSpark, centre, Quaternion());
            if (buzz.Due(0.1)) Scene::Vibrate(false, 0.2f + 0.4f * grown, 0.06f);
        }

        void Release() {
            if (trigger.Time() < kReady || !ball.prop.Alive()) {
                Vanish();
                return;
            }
            way = Vector3::Normalize(player->Head()->GetForward());
            travelled = 0.0f;
            PlaySound(kSwoosh, centre);
            Become(Phase::Flying);
        }

        void Fly() {
            const float step = kSpeed * DeltaTime();
            const Vector3 side = Vector3::Cross(kUp, way);
            RaycastHit wall;
            const bool blocked = FindWall(centre, way, wall, step + 0.6f);
            if (!blocked) centre = centre + way * step;
            travelled += step;
            Show(0.4f, 1.6f, Spin(side.sqrMagnitude() > 0.01f ? Vector3::Normalize(side) : kUp, 0.25f));
            const bool met = blocked || travelled > kFarthest || Others::Ahead(centre + way * step, way, kPersonal) || (hit.Due(0.05) && Strike::Nearest(centre, 1.8f));
            if (!met) return;
            PlaySound(kImpulse, centre);
            Become(Phase::Storm);
        }

        Vector3 Around(Vector3 position) {
            constexpr float kOrbit = 1.8f;
            const Vector3 path = centre - position;
            const float distance = std::max(path.magnitude(), 0.01f);
            const Vector3 inward = path / distance;
            const Vector3 around = Vector3::Cross(kUp, inward);
            if (distance > kOrbit) return inward * std::min(3.0f + distance * 2.5f, 14.0f) + around * 6.0f;
            return around * 7.0f + inward * ((distance - kOrbit * 0.8f) * 6.0f);
        }

        void Storm() {
            const double since = Runtime::Now() - changed;
            const float grown = static_cast<float>(since / kStormTime);
            const float range = Options::jutsuRange.Float();
            const float free = std::max(Others::Nearest(centre) - 0.8f, 0.2f) * 2.0f;
            Show(std::min(0.5f + 0.9f * grown, free), std::min(1.8f, free), Quaternion(0.0f, 0.0f, 0.0f, 1.0f));
            if (collect.Due(0.4)) caught.Collect(centre, range, 20);
            caught.Move([](Vector3 position) { return Swarm::MissPlayers(position, Around(position)); });
            if (hit.Due(0.2)) Strike::Around(centre, range);
            if (gust.Due(0.2)) PlayEffect(kWind, centre, Scene::Look(WaterShapes::Ring(static_cast<float>(gusts++) * 2.4f, 1.0f, 0.2f)));
            if (noise.Due(0.5)) PlaySound(kSlash, centre);
            if (since < kStormTime) return;
            Cloud::Burst(centre, Color(0.8f, 0.95f, 1.0f, 0.5f));
            PlaySound(kImpulse, centre);
            caught.Release();
            Blast::Out(centre, range, Options::jutsuPower.Float(), 0.6f);
            Vanish();
        }

        void Run() {
            if (phase == Phase::Flying) Fly();
            else if (phase == Phase::Storm) Storm();
            else if (phase == Phase::Charging) {
                if (trigger.Stop()) Release();
                else Charge();
            } else if (trigger.Start()) {
                centre = player->RightHand()->GetPosition() + kUp * 0.4f;
                PlaySound(kWindUp, centre);
                Become(Phase::Charging);
            }
        }
    }

    void Register() {
        Registry::AddToggle(Category::kJutsus, "Rasenshuriken", "Hold the right trigger to charge a spinning blade over your hand, let go to throw it. It bursts into a storm", Run, {}, Vanish,
                            Cast::kTriggerMods).supported = Prop::Supported;
    }
}
