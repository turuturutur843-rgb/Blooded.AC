#include "InstantTransmission.hpp"
#include "Categories.hpp"
#include "Ki.hpp"
#include "Scene.hpp"
#include "WaterPlan.hpp"

#include <optional>

namespace BloodedVR::InstantTransmission {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Instant Transmission";
        constexpr int kTeleport = 264;
        constexpr float kRoom = 1.3f;
        constexpr int kCorners = 24;

        Line ring;
        bool aiming = false;

        void Stop() {
            ring.Hide();
            aiming = false;
            Ki::End(Ki::Move::Warp);
        }

        std::optional<RaycastHit> Target() {
            ::Transform* head = player->Head();
            RaycastHit hit;
            if (!FindWall(head->GetPosition(), head->GetForward(), hit, Options::warpFar.Float())) return std::nullopt;
            return hit;
        }

        Vector3 Landing(const RaycastHit& hit) {
            const Vector3 spot = hit.point + hit.normal * 0.5f;
            if (Others::Nearest(spot) >= kRoom) return spot;
            const Vector3 back = Flat(player->Head()->GetPosition() - spot);
            RaycastHit wall;
            return FindWall(spot, back, wall, kRoom + 0.4f) ? spot : spot + back * kRoom;
        }

        void Mark(const RaycastHit& hit) {
            std::vector<Vector3> points;
            const Vector3 first = Vector3::Cross(hit.normal, std::fabs(hit.normal.y) < 0.9f ? kUp : Vector3(1.0f, 0.0f, 0.0f));
            const Vector3 across = Vector3::Normalize(first);
            const Vector3 along = Vector3::Cross(hit.normal, across);
            const float size = 0.35f + 0.04f * std::sin(static_cast<float>(std::fmod(Runtime::Now(), 60.0)) * 8.0f);
            for (int i = 0; i <= kCorners; ++i) {
                const Vector3 round = WaterShapes::Ring(static_cast<float>(i) * 2.0f * WaterShapes::kHalfTurn / kCorners, size);
                points.push_back(hit.point + hit.normal * 0.03f + across * round.x + along * round.z);
            }
            ring.Draw(points, 0.03f, Ki::Tint(1.0f), true);
        }

        void Go(const RaycastHit& hit) {
            const Vector3 from = BodyPosition();
            const Vector3 spot = Landing(hit);
            PlayEffect(Ki::kSpark, from, Quaternion());
            PlaySound(kTeleport, from);
            player->Teleport(spot);
            SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
            PlayEffect(Ki::kSpark, spot, Quaternion());
            PlaySound(kTeleport, spot);
            Scene::Vibrate(false, 0.8f, 0.1f);
        }

        void Run() {
            if (!aiming) {
                if (!input.Pressed(&Buttons::rightTrigger) || !Cast::Free(false) || !Ki::Start(Ki::Move::Warp)) return;
                aiming = true;
            }
            const std::optional<RaycastHit> hit = Target();
            if (input.now.rightTrigger) {
                if (hit) Mark(*hit);
                else ring.Hide();
                return;
            }
            Stop();
            if (hit) Go(*hit);
            else Runtime::Notify(kTitle, "Nothing to land on there, look at the ground or a wall");
        }
    }

    void Register() {
        Registry::AddToggle(Category::kDragonBall, kTitle, "Touch your forehead, hold the right trigger and look somewhere, let go to be there", Run, {}, Stop, Cast::kTriggerMods);
    }
}
