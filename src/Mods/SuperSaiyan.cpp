#include "SuperSaiyan.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Motion.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "WingShape.hpp"

#include <array>
#include <cstddef>

namespace BloodedVR::SuperSaiyan {
    using namespace Game;

    namespace {
        constexpr const char* kSpike = "item_carrot";
        constexpr float kRoot = 0.19f;
        constexpr int kSpark = 44;
        constexpr int kWind = 188;
        constexpr int kFlash = 191;
        constexpr int kDust = 68;
        constexpr int kCharge = 25;
        constexpr int kBurst = 85;
        constexpr double kPowerUp = 1.0;
        constexpr std::size_t kSpikes = 11;

        constexpr float kHair[kSpikes][4] = {
                {0.0f, 1.0f, 0.0f, 1.1f},    {0.32f, 0.95f, 0.18f, 0.95f}, {-0.32f, 0.95f, 0.18f, 0.95f}, {0.68f, 0.75f, 0.0f, 0.85f},
                {-0.68f, 0.75f, 0.0f, 0.85f}, {0.3f, 0.9f, -0.45f, 1.05f},  {-0.3f, 0.9f, -0.45f, 1.05f},  {0.0f, 0.75f, -0.75f, 1.0f},
                {0.65f, 0.45f, -0.55f, 0.8f}, {-0.65f, 0.45f, -0.55f, 0.8f}, {0.0f, 0.95f, 0.4f, 0.8f},
        };

        struct Form {
            int hue;
            int strength;
        };

        constexpr Form kForms[] = {{33, 127}, {0, 127}, {160, 127}, {0, -120}, {225, 100}};

        std::array<Cast::Summon, kSpikes> hair;
        Player* owner = nullptr;
        float jump = 0.0f;
        float most = 0.0f;
        double started = 0.0;
        int form = -1;
        bool on = false;
        bool burst = false;
        Pace build;
        Pace gust;
        Pace spark;

        void Strengthen(float amount) {
            if (owner != player) {
                owner = player;
                jump = player->Get("jumpMultiplier");
                most = player->Get("maxJumpSpeed");
            }
            player->Set("jumpMultiplier", jump * amount);
            player->Set("maxJumpSpeed", most * amount);
        }

        void Shave() {
            for (Cast::Summon& spike : hair) spike.Remove();
        }

        void Grow() {
            if (form != Options::saiyanForm.Int()) {
                Shave();
                form = Options::saiyanForm.Int();
            }
            const Form& look = kForms[static_cast<std::size_t>(form)];
            ::Transform* head = player->Head();
            const Quaternion turned = head->GetRotation();
            const float scale = Cast::BodyScale();
            const Vector3 crown = head->GetPosition() + Velocity() * DeltaTime() + turned * Vector3(0.0f, 0.09f, -0.07f) * scale;
            const float sway = static_cast<float>(std::fmod(Runtime::Now(), 60.0)) * 7.0f;
            for (std::size_t i = 0; i < kSpikes; ++i) {
                const auto& [x, y, z, size] = kHair[i];
                const Vector3 out = turned * Vector3::Normalize(Vector3(x + 0.03f * std::sin(sway + static_cast<float>(i)), y, z));
                const float grown = std::min(size * scale, 2.5f);
                const Vector3 root = crown + out * (0.05f * scale + kRoot * grown);
                if (!hair[i].prop.Alive() && !build.Due(0.05)) continue;
                if (!hair[i].Have(kSpike, root, look.hue, look.strength, grown)) continue;
                hair[i].prop.Resize(Prop::SizeFor(grown));
                hair[i].prop.Move(root, Wings::Turn(kDown, out));
            }
        }

        void Glow() {
            const Vector3 body = BodyPosition();
            if (gust.Due(1.3) && EffectsFree()) PlayEffect(kWind, body + kDown * (0.4f * Cast::BodyScale()), Scene::Look(Vector3(0.05f, 1.0f, 0.0f)));
            if (spark.Due(0.9) && EffectsFree()) PlayEffect(kSpark, body, Quaternion());
        }

        void Run() {
            const double time = Runtime::Now() - started;
            if (time < kPowerUp) {
                for (const bool left : {true, false}) Scene::Vibrate(left, 0.2f + 0.6f * static_cast<float>(time / kPowerUp), 0.05f);
                return;
            }
            if (!burst) {
                burst = true;
                const Vector3 body = BodyPosition();
                RaycastHit ground;
                PlayEffect(kFlash, body, Quaternion());
                PlayEffect(kDust, FindWall(body, kDown, ground, 3.0f) ? ground.point : body, Quaternion());
                PlaySound(kBurst, body);
            }
            Strengthen(Options::saiyanPower.Float());
            Grow();
            Glow();
        }

        void Wake() {
            on = true;
            burst = false;
            started = Runtime::Now();
            form = Options::saiyanForm.Int();
            PlaySound(kCharge, BodyPosition());
        }

        void Calm() {
            on = false;
            Shave();
            if (owner && owner == player) Strengthen(1.0f);
            owner = nullptr;
        }
    }

    float Boost() { return on ? 1.3f : 1.0f; }

    void Register() {
        Registry::AddToggle(Category::kDragonBall, "Super Saiyan", "Golden spiky hair everyone can see. You run faster, jump higher and your ki blasts get bigger", Run, Wake, Calm,
                            {"Speed Boost", "Grip Speed Boost"}).supported = [] { return Prop::Supported() && HasField("GorillaLocomotion", "jumpMultiplier"); };
    }
}
