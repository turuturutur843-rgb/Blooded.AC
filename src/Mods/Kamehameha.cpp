#include "Kamehameha.hpp"
#include "Blast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Ki.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Strike.hpp"

#include <array>
#include <limits>

namespace BloodedVR::Kamehameha {
    using namespace Game;

    namespace {
        constexpr int kCharge = 96;
        constexpr int kFire = 95;
        constexpr int kImpulse = 91;
        constexpr float kSmall = 0.1f;
        constexpr float kFull = 0.34f;
        constexpr float kGrowTime = 1.6f;
        constexpr float kReady = 0.6f;
        constexpr float kThrust = 0.2f;
        constexpr float kSpeed = 20.0f;
        constexpr float kShortest = 1.0f;
        constexpr double kLongest = 4.0;
        constexpr double kRest = 0.6;
        constexpr std::size_t kBeads = 16;

        enum class Phase { Idle, Charging, Firing };

        Phase phase = Phase::Idle;
        Cast::Summon ball;
        std::array<Cast::Summon, kBeads> beads;
        Line core;
        Pace build;
        Pace hit;
        Pace spark;
        Pace push;
        Pace buzz;
        Pace hum;
        Vector3 aim;
        double since = 0.0;
        double rested = 0.0;
        float nearest = 0.0f;
        float length = 0.0f;
        float moved = 0.0f;
        float width = kSmall;

        Vector3 Palms() { return (player->LeftHand()->GetPosition() + player->RightHand()->GetPosition()) * 0.5f; }

        void Vanish() {
            ball.Remove();
            for (Cast::Summon& bead : beads) bead.Remove();
            core.Hide();
            phase = Phase::Idle;
            rested = Runtime::Now() + kRest;
            Ki::End(Ki::Move::Beam);
        }

        float Ahead() { return Vector3::Dot(Palms() - player->Head()->GetPosition(), player->Head()->GetForward()); }

        void Begin() {
            if (Runtime::Now() < rested || !Ki::BothPressed() || !Ki::Start(Ki::Move::Beam)) return;
            phase = Phase::Charging;
            since = Runtime::Now();
            nearest = std::numeric_limits<float>::max();
            width = kSmall;
            PlaySound(kCharge, Palms());
        }

        void Launch(Vector3 palms) {
            phase = Phase::Firing;
            since = Runtime::Now();
            length = 0.0f;
            moved = 0.0f;
            aim = Vector3::Normalize(player->Head()->GetForward());
            PlayEffect(Ki::kFlash, palms, Quaternion());
            PlaySound(kFire, palms);
        }

        void Charge() {
            const float scale = Cast::BodyScale();
            const Vector3 palms = Palms();
            const bool apart = Vector3::Distance(player->LeftHand()->GetPosition(), player->RightHand()->GetPosition()) > 0.6f * scale;
            if (!Ki::BothTriggers() || apart) {
                Vanish();
                return;
            }
            const auto time = static_cast<float>(Runtime::Now() - since);
            width = (kSmall + (kFull - kSmall) * std::clamp(time / kGrowTime, 0.0f, 1.0f)) * scale * SuperSaiyan::Boost();
            const Vector3 centre = palms + player->Head()->GetForward() * (0.05f * scale);
            const bool ready = Ki::Show(ball, centre, width, Ki::Hue());
            for (Cast::Summon& bead : beads) if (ready && (bead.prop.Alive() || build.Due(0.06))) Ki::Show(bead, centre, width * 0.6f, Ki::Hue());
            if (buzz.Due(0.1)) for (const bool left : {true, false}) Scene::Vibrate(left, 0.2f + 0.5f * std::min(time / kGrowTime, 1.0f), 0.05f);
            if (spark.Due(0.7) && EffectsFree()) PlayEffect(Ki::kSpark, centre, Quaternion());
            const float ahead = Ahead();
            nearest = std::min(nearest, ahead);
            if (time > kReady && ahead - nearest > kThrust * scale) Launch(palms);
        }

        float Room(Vector3 from) {
            constexpr int kChecks = 14;
            const float wanted = Options::beamLong.Float();
            RaycastHit wall;
            const float free = FindWall(from, aim, wall, wanted) ? wall.distance : wanted;
            for (int i = 0; i <= kChecks; ++i) {
                const float along = free * static_cast<float>(i) / kChecks;
                if (Others::Nearest(from + aim * along) < Ki::kPersonal) return std::max(along - Ki::kPersonal * 0.5f, 0.0f);
            }
            return free;
        }

        void Finish(Vector3 tip) {
            Cloud::Burst(tip, Ki::Tint(0.9f));
            PlaySound(kImpulse, tip);
            Strike::Around(tip, Ki::Range(0.7f));
            Blast::Out(tip, Ki::Range(1.0f), Options::kiPower.Float());
            for (const bool left : {true, false}) Scene::Vibrate(left, 1.0f, 0.25f);
            Vanish();
        }

        void Fire() {
            const float scale = Cast::BodyScale();
            const float step = kSpeed * DeltaTime();
            const Vector3 wanted = Vector3::Normalize(player->Head()->GetForward());
            aim = Vector3::Normalize(aim + (wanted - aim) * Follow(9.0f));
            const Vector3 from = Palms() + aim * (0.15f * scale);
            const float room = Room(from);
            length = std::min(length + step, room);
            const Vector3 tip = from + aim * length;
            if (room < kShortest) {
                Vanish();
                return;
            }
            if (!Ki::BothTriggers() || Runtime::Now() - since > kLongest) {
                Finish(tip);
                return;
            }
            const float thick = width * 1.5f;
            const float gap = length / static_cast<float>(kBeads);
            moved = std::fmod(moved + step, std::max(gap, 0.01f));
            Ki::Show(ball, tip, thick * 1.7f, Ki::Hue());
            for (std::size_t i = 0; i < kBeads; ++i) if (beads[i].prop.Alive() || build.Due(0.06)) Ki::Show(beads[i], from + aim * (gap * static_cast<float>(i) + moved), i == 0 ? thick * 0.7f : thick, Ki::Hue());
            core.Draw({from, tip}, thick * 0.55f, Ki::Tint(0.85f), false);
            if (buzz.Due(0.05)) for (const bool left : {true, false}) Scene::Vibrate(left, 0.8f, 0.05f);
            if (hum.Due(0.8)) PlaySound(kFire, tip);
            if (hit.Due(0.15)) Strike::Hit([&](Vector3 position) { return Strike::Away(position, from, tip) < 1.0f + thick; });
            if (spark.Due(0.3) && EffectsFree()) PlayEffect(Ki::kSpark, tip, Quaternion());
            if (length >= room && push.Due(0.7)) Blast::Out(tip, Ki::Range(0.5f), Options::kiPower.Float() * 0.7f);
        }

        void Run() {
            if (phase == Phase::Idle) Begin();
            else if (phase == Phase::Charging) Charge();
            else Fire();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kDragonBall, "Kamehameha", "Cup your hands together, hold both triggers to charge, then push them forward for a giant beam", Run, {}, Vanish,
                            Cast::kTriggerMods).supported = Prop::Supported;
    }
}
