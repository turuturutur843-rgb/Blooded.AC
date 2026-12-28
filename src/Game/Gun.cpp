#include "Gun.hpp"
#include "Core.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace BloodedVR {
    using namespace Game;

    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr float kRange = 500.0f;
        constexpr float kMissLength = 40.0f;
        constexpr int kSteps = 48;

        enum Beam { kStraight, kSpark, kCoil, kRipple, kBow };
        enum Paint { kAccent, kHitOrMiss, kRainbow, kWhite };

        float Jitter() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX) * 2.0f - 1.0f; }

        Color BeamColour(bool hit) {
            switch (Options::gunColour.Int()) {
                case kHitOrMiss: return hit ? Color(0.25f, 0.95f, 0.45f, 1.0f) : Color(1.0f, 0.35f, 0.35f, 1.0f);
                case kRainbow: return Hue(static_cast<float>(Runtime::Now()) * 0.25f);
                case kWhite: return Color(1.0f, 1.0f, 1.0f, 1.0f);
                default: return ThemeColour();
            }
        }

        Vector3 Aim(::Transform* hand, bool left) {
            ::Transform* tracked = player->Part(left ? "leftHandTransform" : "rightHandTransform");
            ::Transform* source = tracked && tracked->Alive() ? tracked : hand;
            const float tilt = Options::gunTilt.Float() * kPi / 180.0f;
            return Vector3::Normalize(source->GetForward() * std::cos(tilt) + source->GetUp() * std::sin(tilt));
        }

        std::vector<Vector3> Path(Vector3 from, Vector3 to) {
            const int beam = Options::gunStyle.Int();
            const Vector3 along = to - from;
            const float length = along.magnitude();
            if (beam == kStraight || length < 0.05f) return {from, to};
            const Vector3 forward = along / length;
            const Vector3 other = std::fabs(forward.y) < 0.9f ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f);
            const Vector3 side = Vector3::Normalize(Vector3::Cross(other, forward));
            const Vector3 rise = Vector3::Cross(forward, side);
            const float time = static_cast<float>(Runtime::Now());
            const float reach = std::min(0.05f + length * 0.012f, 0.25f);
            std::vector<Vector3> points{from};
            points.reserve(kSteps + 1);
            for (int i = 1; i < kSteps; ++i) {
                const float t = static_cast<float>(i) / kSteps;
                const float ends = std::min({t * 6.0f, (1.0f - t) * 6.0f, 1.0f});
                float across = 0.0f;
                float above = 0.0f;
                if (beam == kSpark) {
                    across = Jitter() * t;
                    above = Jitter() * t;
                } else if (beam == kCoil) {
                    const float turn = t * length * 5.0f - time * 9.0f;
                    across = std::cos(turn) * (1.0f - t * 0.7f);
                    above = std::sin(turn) * (1.0f - t * 0.7f);
                } else if (beam == kRipple) {
                    const float bump = t - std::fmod(time * 0.8f, 1.0f);
                    above = std::sin(t * length * 8.0f) * std::exp(-bump * bump * 60.0f);
                } else if (beam == kBow) {
                    above = 4.0f * t * (1.0f - t) * 3.0f;
                }
                points.push_back(from + along * t + (side * across + rise * above) * (reach * ends));
            }
            points.push_back(to);
            return points;
        }
    }

    void Gun::Tick(float repeatDelay, const Action& action, bool needsHit) {
        const bool left = Options::gunHand.Int() == 1;
        const bool aiming = left ? input.now.leftGrip : input.now.rightGrip;
        const bool firing = left ? input.now.leftTrigger : input.now.rightTrigger;
        ::Transform* hand = left ? player->LeftHand() : player->RightHand();
        if (!aiming || !hand) {
            Hide();
            wasFiring = firing;
            return;
        }

        const Vector3 direction = Aim(hand, left);
        const Vector3 origin = Options::gunOrigin.Int() == 1 ? player->Head()->GetPosition() : hand->GetPosition();
        active = true;
        from = origin;
        toward = direction;
        RaycastHit hit;
        const bool found = Raycast(origin, direction, hit, kRange, kMapLayers);
        aimed = found;
        target = hit;
        const Vector3 end = found ? hit.point : origin + direction * kMissLength;
        const Color colour = BeamColour(found);

        line.Draw(Path(origin, end), Options::gunWidth.Float(), colour, true);
        const float size = Options::gunPointer.Float() * (firing ? 1.3f : 1.0f);
        ::GameObject* sphere = pointer.Get();
        if (!sphere) {
            sphere = Primitive(::PrimitiveType::Sphere, end, Quaternion(), Vector3(size, size, size), colour, false);
            pointer.Set(sphere);
        }
        sphere->GetTransform()->SetPosition(end);
        sphere->GetTransform()->SetLocalScale(Vector3(size, size, size));
        reinterpret_cast<::Renderer*>(sphere->GetComponent(::Renderer::GetType()))->GetMaterial()->SetColor(colour);

        const double now = Runtime::Now();
        const bool ready = !wasFiring || (repeatDelay >= 0.0f && now >= nextShot);
        wasFiring = firing;
        if (!found) hit.point = end;
        if ((!found && needsHit) || !firing || !ready || now < nextShot) return;
        nextShot = now + std::max(repeatDelay, 0.0f);
        action(hit);
    }

    void Gun::Hide() {
        aimed = false;
        active = false;
        line.Hide();
        pointer.Destroy();
    }
}
