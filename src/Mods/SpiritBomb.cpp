#include "SpiritBomb.hpp"
#include "Blast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Ki.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Strike.hpp"
#include "WaterPlan.hpp"

#include <array>

namespace BloodedVR::SpiritBomb {
    using namespace Game;

    namespace {
        constexpr int kCharge = 697;
        constexpr int kHum = 189;
        constexpr int kThrow = 85;
        constexpr int kBoom = 124;
        constexpr int kBlue = 165;
        constexpr float kSmall = 0.2f;
        constexpr float kLarge = 2.0f;
        constexpr float kGrowTime = 5.0f;
        constexpr float kReady = 1.0f;
        constexpr float kSpeed = 11.0f;
        constexpr float kGather = 4.0f;
        constexpr double kLongest = 6.0;
        constexpr std::size_t kSparks = 6;

        enum class Phase { Idle, Growing, Flying };

        struct Mote {
            Cast::Summon ball;
            int index = 0;
            float share = 0.0f;
        };

        Phase phase = Phase::Idle;
        Cast::Summon bomb;
        std::array<Mote, kSparks> motes;
        Pace build;
        Pace buzz;
        Pace hum;
        Vector3 centre;
        Vector3 way;
        double since = 0.0;
        float width = kSmall;
        int count = 0;

        void Vanish() {
            bomb.Remove();
            for (Mote& mote : motes) mote.ball.Remove();
            phase = Phase::Idle;
            Ki::End(Ki::Move::Bomb);
        }

        void Begin() {
            if (!Ki::BothPressed() || !Ki::Start(Ki::Move::Bomb)) return;
            phase = Phase::Growing;
            since = Runtime::Now();
            width = kSmall;
            for (std::size_t i = 0; i < kSparks; ++i) motes[i].share = static_cast<float>(i) / kSparks;
            PlaySound(kCharge, player->Head()->GetPosition());
        }

        void Gather() {
            for (Mote& mote : motes) {
                mote.share += DeltaTime() * 0.7f;
                if (mote.share >= 1.0f) {
                    mote.share -= 1.0f;
                    mote.index = count++;
                }
                const float far = kGather * (1.0f - mote.share) * (1.0f - mote.share);
                Vector3 out = WaterShapes::Ball(mote.index);
                out.y = std::fabs(out.y) * 0.5f;
                Vector3 position = centre + out * far;
                if (Others::Nearest(position) < 1.0f) position = centre;
                if (mote.ball.prop.Alive() || build.Due(0.1)) Ki::Show(mote.ball, position, 0.13f * Cast::BodyScale(), kBlue);
            }
        }

        void Throw() {
            if (Runtime::Now() - since < kReady || !bomb.prop.Alive()) {
                Vanish();
                return;
            }
            for (Mote& mote : motes) mote.ball.Remove();
            way = Vector3::Normalize(player->Head()->GetForward());
            since = Runtime::Now();
            phase = Phase::Flying;
            Ki::End(Ki::Move::Bomb);
            PlaySound(kThrow, centre);
            for (const bool left : {true, false}) Scene::Vibrate(left, 0.9f, 0.2f);
        }

        void Grow() {
            const float scale = Cast::BodyScale();
            const Vector3 left = player->LeftHand()->GetPosition();
            const Vector3 right = player->RightHand()->GetPosition();
            const Vector3 palms = (left + right) * 0.5f;
            const bool down = std::max(left.y, right.y) < player->Head()->GetPosition().y;
            if (down || !Ki::BothTriggers()) {
                Throw();
                return;
            }
            const float grown = std::clamp(static_cast<float>(Runtime::Now() - since) / kGrowTime, 0.0f, 1.0f);
            RaycastHit roof;
            const float room = FindWall(palms, kUp, roof, 3.0f) ? roof.distance - 0.25f * scale : 3.0f;
            const float free = (Others::Nearest(centre) - 0.6f) * 2.0f;
            const float wanted = std::min({(kSmall + (kLarge - kSmall) * grown) * scale * (SuperSaiyan::Boost() > 1.0f ? 1.2f : 1.0f), room, free, 2.0f});
            width += (std::max(wanted, 0.17f) - width) * Follow(8.0f);
            centre = palms + kUp * (0.2f * scale + width * 0.5f);
            Ki::Show(bomb, centre, width, kBlue);
            Gather();
            if (hum.Due(1.2)) PlaySound(kHum, centre);
            if (buzz.Due(0.12)) for (const bool side : {true, false}) Scene::Vibrate(side, 0.15f + 0.45f * grown, 0.06f);
        }

        void Burst() {
            Cloud::Burst(centre, Color(0.4f, 0.75f, 1.0f, 0.9f));
            Cloud::Puff(centre + kUp, Color(0.8f, 0.9f, 1.0f, 0.6f));
            PlayEffect(Ki::kFlash, centre, Quaternion());
            PlaySound(kBoom, centre);
            const float share = 0.5f + 0.75f * width / kLarge;
            Strike::Around(centre, Ki::Range(share * 1.2f));
            Blast::Out(centre, Ki::Range(share * 1.4f), Options::kiPower.Float());
            for (const bool left : {true, false}) Scene::Vibrate(left, 1.0f, 0.4f);
            Vanish();
        }

        void Fly() {
            const float step = kSpeed * DeltaTime();
            const float radius = width * 0.5f;
            RaycastHit wall;
            if (FindWall(centre, way, wall, step + radius * 0.7f) || Others::Ahead(centre + way * step, way, radius + Ki::kPersonal) || Strike::Nearest(centre, radius + 0.6f) ||
                Runtime::Now() - since > kLongest) {
                Burst();
                return;
            }
            centre = centre + way * step;
            Ki::Show(bomb, centre, width, kBlue);
        }

        void Run() {
            if (phase == Phase::Idle) Begin();
            else if (phase == Phase::Growing) Grow();
            else Fly();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kDragonBall, "Spirit Bomb", "Raise both hands over your head and hold both triggers to gather energy, then swing down to throw it", Run, {}, Vanish,
                            Cast::kTriggerMods).supported = Prop::Supported;
    }
}
