#include "DestructoDisc.hpp"
#include "Blast.hpp"
#include "Categories.hpp"
#include "Ki.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Strike.hpp"
#include "WingShape.hpp"

namespace BloodedVR::DestructoDisc {
    using namespace Game;

    namespace {
        constexpr const char* kDisc = "item_disc";
        constexpr int kGold = 33;
        constexpr int kSpinUp = 608;
        constexpr int kSwing = 170;
        constexpr int kSlice = 205;
        constexpr float kBig = 2.4f;
        constexpr float kReady = 0.4f;
        constexpr float kSpeed = 17.0f;
        constexpr float kNear = 1.6f;
        constexpr double kLongest = 4.0;

        enum class Phase { Idle, Spinning, Flying };

        Phase phase = Phase::Idle;
        Cast::Summon disc;
        Pace hit;
        Pace buzz;
        Vector3 centre;
        Vector3 way;
        Vector3 tilt = kUp;
        double since = 0.0;

        void Vanish() {
            disc.Remove();
            phase = Phase::Idle;
            Ki::End(Ki::Move::Disc);
        }

        void Fade() {
            PlayEffect(Ki::kSpark, centre, Quaternion());
            Vanish();
        }

        void Show(float share) {
            const float size = std::clamp(kBig * share * Cast::BodyScale(), 0.3f, 2.5f);
            if (!disc.Have(kDisc, centre, kGold, Ki::kStrong, size)) return;
            disc.prop.Resize(Prop::SizeFor(size));
            const float turn = static_cast<float>(std::fmod(Runtime::Now(), 60.0)) * 24.0f;
            disc.prop.Move(centre, Wings::Turn(kUp, tilt) * Spin(kUp, turn));
        }

        void Begin() {
            if (!input.Pressed(&Buttons::rightTrigger) || !Cast::Free(false) || !Ki::Start(Ki::Move::Disc)) return;
            phase = Phase::Spinning;
            since = Runtime::Now();
            tilt = kUp;
            PlaySound(kSpinUp, player->RightHand()->GetPosition());
        }

        void Charge() {
            const float time = static_cast<float>(Runtime::Now() - since);
            centre = player->RightHand()->GetPosition() + kUp * (0.3f * Cast::BodyScale());
            if (Others::Nearest(centre) < 0.9f) {
                Vanish();
                return;
            }
            Show(std::clamp(time / 0.6f, 0.2f, 1.0f));
            if (buzz.Due(0.08)) Scene::Vibrate(false, 0.35f, 0.04f);
            if (input.now.rightTrigger) return;
            if (time < kReady) {
                Vanish();
                return;
            }
            way = Vector3::Normalize(player->Head()->GetForward());
            since = Runtime::Now();
            phase = Phase::Flying;
            Ki::End(Ki::Move::Disc);
            PlaySound(kSwing, centre);
        }

        void Fly() {
            const Vector3 eyes = player->Head()->GetPosition();
            const Vector3 look = player->Head()->GetForward();
            const float far = Vector3::Distance(centre, eyes) + 6.0f;
            const Vector3 wanted = Vector3::Normalize(eyes + look * far - centre);
            way = Vector3::Normalize(way + (wanted - way) * Follow(4.0f));
            const Vector3 side = Vector3::Cross(kUp, way);
            const Vector3 lean = Vector3::Cross(way, side);
            if (lean.magnitude() > 0.1f) tilt = Vector3::Normalize(lean);
            const float step = kSpeed * DeltaTime();
            RaycastHit wall;
            if (Others::Ahead(centre, way, step + kNear) || Others::Nearest(centre) < kNear || Runtime::Now() - since > kLongest) {
                Fade();
                return;
            }
            if (FindWall(centre, way, wall, step + 0.25f)) {
                centre = wall.point;
                PlaySound(kSlice, centre);
                Blast::Out(centre, Ki::Range(0.4f), Options::kiPower.Float() * 0.6f);
                Fade();
                return;
            }
            centre = centre + way * step;
            Show(1.0f);
            if (hit.Due(0.1) && Strike::Around(centre, 1.3f) > 0) {
                PlaySound(kSlice, centre);
                Scene::Vibrate(false, 0.8f, 0.08f);
            }
        }

        void Run() {
            if (phase == Phase::Idle) Begin();
            else if (phase == Phase::Spinning) Charge();
            else Fly();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kDragonBall, "Destructo Disc", "Raise your right hand and hold the trigger for a spinning disc, let go to throw it. It flies where you look", Run, {},
                            Vanish, Cast::kTriggerMods).supported = Prop::Supported;
    }
}
