#include "RedBlue.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Loot.hpp"
#include "Motion.hpp"
#include "Orb.hpp"
#include "Prefabs.hpp"
#include "Prop.hpp"
#include "Sound.hpp"
#include "Swarm.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <exception>
#include <string>

namespace BloodedVR::RedBlue {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Red And Blue";
        constexpr int kRedHue = 0;
        constexpr int kBlueHue = 170;
        constexpr int kPurpleHue = 200;
        constexpr float kSmallBall = 0.3f;
        constexpr float kWholeBall = 0.4f;
        constexpr float kChargedBall = 0.55f;
        constexpr float kThrownBall = 2.0f;
        constexpr float kAbove = 0.28f;
        constexpr float kApart = 0.55f;
        constexpr float kTogether = 0.22f;
        constexpr float kReach = 1.3f;
        constexpr float kOrbit = 0.8f;
        constexpr float kThrowSpeed = 14.0f;
        constexpr double kThrowTime = 1.8;
        constexpr double kChargeTime = 0.25;
        constexpr double kSplitTime = 0.6;
        constexpr double kBlastTime = 0.8;
        constexpr double kBlastGap = 1.0;
        constexpr double kCollectGap = 0.4;
        constexpr double kRetry = 3.0;
        constexpr std::size_t kMostRemakes = 5;
        constexpr int kSpark = 44;
        constexpr int kBurst = 191;

        enum class Phase { Off, Whole, Split, Thrown };

        Orb red;
        Orb blue;
        Swarm pulled;
        Swarm flung;
        std::deque<double> remakes;
        Mod* mod = nullptr;
        Phase phase = Phase::Off;
        Vector3 redAt;
        Vector3 blueAt;
        Vector3 launch;
        Vector3 blastFrom;
        bool fresh = false;
        bool triggerBefore = false;
        double charged = 0.0;
        double changed = 0.0;
        double nextCollect = 0.0;
        double nextBlast = 0.0;
        double blastEnds = 0.0;
        double nextMake = 0.0;

        void DropItems() {
            pulled.Release();
            flung.Release();
            blastEnds = 0.0;
        }

        void Stop() {
            phase = Phase::Off;
            DropItems();
            red.Remove();
            blue.Remove();
            remakes.clear();
        }

        void TurnOff(const std::string& why) {
            Stop();
            Runtime::Notify(kTitle, why);
            if (mod) Runtime::SetEnabled(*mod, false, false);
        }

        void Chase(Vector3& position, Vector3 wanted, float speed) {
            position = Vector3::Distance(position, wanted) > 4.0f ? wanted : position + (wanted - position) * std::min(DeltaTime() * speed, 1.0f);
        }

        void Show(int redHue, float redScale, int blueHue, float blueScale) {
            red.Place(redAt);
            blue.Place(blueAt);
            red.Style(redHue, Prop::SizeFor(redScale));
            blue.Style(blueHue, Prop::SizeFor(blueScale));
        }

        bool Own(::Component* item) { return item == red.item.Get() || item == blue.item.Get(); }

        void Become(Phase next) {
            phase = next;
            changed = Runtime::Now();
            charged = 0.0;
            fresh = false;
        }

        Vector3 Around(Vector3 centre, Vector3 position, float orbit, float fastest) {
            const Vector3 path = centre - position;
            const float distance = std::max(path.magnitude(), 0.01f);
            const Vector3 inward = path / distance;
            const Vector3 around = Vector3::Cross(kUp, inward);
            if (distance > orbit) return inward * std::min(3.0f + distance * 2.5f, fastest) + around * std::min(distance, 3.0f);
            return around * 3.5f + inward * ((distance - orbit * 0.8f) * 6.0f);
        }

        void Blast(Vector3 from) {
            const double now = Runtime::Now();
            blastFrom = from;
            blastEnds = now + kBlastTime;
            nextBlast = now + kBlastGap;
            nextCollect = now + kBlastGap;
            pulled.Release();
            flung.Release();
            flung.Collect(from, Options::orbRange.Float(), static_cast<std::size_t>(Options::orbCount.Int()), Own);
            PlayEffect(kBurst, from, Quaternion());
        }

        void Fling() {
            if (flung.Empty()) return;
            if (Runtime::Now() >= blastEnds) {
                flung.Release();
                return;
            }
            flung.Fling([](Vector3 position) {
                Vector3 way = position - blastFrom;
                way = way.magnitude() > 0.05f ? Vector3::Normalize(way) : kUp;
                way.y = std::max(way.y, 0.25f);
                return Swarm::MissPlayers(position, Vector3::Normalize(way) * Options::orbBlast.Float());
            });
        }

        void Pull(Vector3 centre, float range, float orbit, float fastest, double gap) {
            const double now = Runtime::Now();
            if (now >= nextCollect) {
                nextCollect = now + gap;
                pulled.Collect(centre, range, static_cast<std::size_t>(Options::orbCount.Int()), Own);
            }
            pulled.Move([&](Vector3 position) { return Around(centre, position, orbit, fastest); });
        }

        void Whole(Vector3 left, Vector3 right, float gap, float scale) {
            const double now = Runtime::Now();
            const bool both = input.now.leftTrigger && input.now.rightTrigger;
            const float centred = std::clamp((0.6f - gap) / 0.3f, 0.0f, 1.0f);
            const Vector3 wanted = Vector3::Lerp(right, (left + right) * 0.5f, centred) + kUp * (kAbove * scale);
            Chase(redAt, wanted, 16.0f);
            blueAt = redAt;
            const float size = (charged > 0.0 ? kChargedBall : kWholeBall) * scale;
            Show(kPurpleHue, size, kPurpleHue, size);
            if (!input.now.leftTrigger && !input.now.rightTrigger) fresh = true;
            if (both && fresh && charged == 0.0) charged = now;
            if (charged == 0.0) return;
            if (both && gap > kApart) {
                PlayEffect(kSpark, redAt, Quaternion());
                Become(Phase::Split);
                nextCollect = 0.0;
                triggerBefore = true;
            } else if (!both && now - charged >= kChargeTime) {
                launch = Vector3::Normalize(player->Head()->GetForward());
                Become(Phase::Thrown);
                nextCollect = 0.0;
                SoundBoard::PlayBuiltIn("Purple Blast");
            } else if (!both) {
                charged = 0.0;
            }
        }

        void Split(Vector3 left, Vector3 right, float gap, float scale) {
            const double now = Runtime::Now();
            const Vector3 ahead = Flat(player->Head()->GetForward());
            const bool pulling = input.now.leftTrigger && now - changed >= kSplitTime;
            const bool pressed = input.now.rightTrigger && !triggerBefore;
            triggerBefore = input.now.rightTrigger;
            const float kick = blastEnds > now ? static_cast<float>((blastEnds - now) / kBlastTime) : 0.0f;
            Chase(blueAt, left + kUp * (kAbove * scale) + (pulling ? ahead * kReach + kUp * 0.3f : Vector3(0.0f, 0.0f, 0.0f)), pulling ? 7.0f : 16.0f);
            Chase(redAt, right + kUp * (kAbove * scale) + ahead * (kReach * kick), 16.0f);
            Show(kRedHue, (kSmallBall + 0.25f * kick) * scale, kBlueHue, (pulling ? kChargedBall : kSmallBall) * scale);
            if (pulling) Pull(blueAt, Options::orbRange.Float(), kOrbit, 14.0f, kCollectGap);
            else if (!pulled.Empty()) pulled.Release();
            if (pressed && now >= nextBlast) Blast(redAt);
            if (gap < kTogether && now - changed >= kSplitTime) {
                pulled.Release();
                PlayEffect(kSpark, (redAt + blueAt) * 0.5f, Quaternion());
                Become(Phase::Whole);
            }
        }

        void Thrown() {
            const double now = Runtime::Now();
            const float time = static_cast<float>(now - changed);
            const float step = kThrowSpeed * DeltaTime();
            RaycastHit hit;
            const bool wall = FindWall(redAt, launch, hit, step + 0.6f);
            if (!wall) redAt = redAt + launch * step;
            blueAt = redAt;
            const float size = kChargedBall + (kThrownBall - kChargedBall) * std::min(time * 2.0f, 1.0f);
            Show(kPurpleHue, size, kPurpleHue, size);
            Pull(redAt, 5.0f, 1.6f, 22.0f, 0.2);
            if (!wall && time < kThrowTime) return;
            Blast(redAt);
            Become(Phase::Whole);
        }

        bool Ready() {
            if (red.Alive() && blue.Alive()) return true;
            const double now = Runtime::Now();
            if (now < nextMake) return false;
            nextMake = now + kRetry;
            while (!remakes.empty() && now - remakes.front() > 60.0) remakes.pop_front();
            if (remakes.size() >= kMostRemakes) {
                TurnOff("The game keeps taking the balls away");
                return false;
            }
            DropItems();
            red.Remove();
            blue.Remove();
            redAt = blueAt = player->RightHand()->GetPosition() + kUp * kAbove;
            if (!red.Make(redAt) || !blue.Make(blueAt)) {
                red.Remove();
                blue.Remove();
                return false;
            }
            remakes.push_back(now);
            Become(Phase::Whole);
            return true;
        }

        void Run() {
            if (!NetPlayer::Local()) {
                DropItems();
                red.Forget();
                blue.Forget();
                remakes.clear();
                nextMake = Runtime::Now() + 1.0;
                return;
            }
            if (!Ready()) return;
            const float size = player->Scale();
            const float scale = std::isfinite(size) && size > 0.05f ? size : 1.0f;
            const Vector3 left = player->LeftHand()->GetPosition();
            const Vector3 right = player->RightHand()->GetPosition();
            const float gap = Vector3::Distance(left, right) / scale;
            Fling();
            if (phase == Phase::Whole) Whole(left, right, gap, scale);
            else if (phase == Phase::Split) Split(left, right, gap, scale);
            else Thrown();
        }
    }

    void Tick() {
        if (phase == Phase::Off) return;
        try {
            Run();
        } catch (const std::exception& error) {
            TurnOff(error.what());
        }
    }

    void Register() {
        mod = &Registry::AddToggle(Category::kAbilities, kTitle, "Hold both triggers: pull apart for Blue (left) and Red (right), let go to shoot purple", {},
                                   [] {
                                       if (phase != Phase::Off) return;
                                       phase = Phase::Whole;
                                       nextMake = 0.0;
                                       remakes.clear();
                                   },
                                   Stop, {"Web Shooters", "Up & Down"});
        mod->supported = [] { return Orb::Supported() && Loot::Supported(); };
    }
}
