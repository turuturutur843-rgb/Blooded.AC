#include "Susanoo.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "FigureMoves.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Strike.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace BloodedVR::Susanoo {
    using namespace Game;

    namespace {
        constexpr const char* kSwordItem = "item_great_sword_galaxy";
        constexpr int kHues[] = {200, 165, 85, 0, 30};
        constexpr int kStrong = 127;
        constexpr int kFlash = 191;
        constexpr int kWake = 189;
        constexpr float kSize = 2.4f;
        constexpr float kSwordTip = 0.88f;
        constexpr float kSwordGrip = 0.15f;
        constexpr float kLowest = -0.4f;
        constexpr float kShy = 6.0f;
        constexpr float kGuard = 3.5f;
        constexpr float kReach = 1.8f;
        constexpr float kAbove = 0.7f;
        constexpr float kTall = 0.85f;
        constexpr double kGone = 3.0;
        constexpr std::size_t kShown = Figure::kLeftLeg;

        std::array<Cast::Summon, kShown> parts;
        Cast::Summon sword;
        Pace hit;
        Pace look;
        Vector3 left = kDown;
        Vector3 right = kDown;
        Vector3 blade = kUp;
        Vector3 ahead;
        float room = 100.0f;
        double returns = 0.0;
        int colour = -1;

        Vector3 Chase(Vector3 now, Vector3 wanted) {
            const Vector3 next = now + (wanted - now) * Follow(12.0f);
            return next.magnitude() > 0.05f ? Vector3::Normalize(next) : wanted;
        }

        Vector3 Raise(Vector3 way, float lowest) {
            if (way.y >= lowest) return way;
            const Vector3 flat = Flat(way);
            const float across = std::sqrt(1.0f - lowest * lowest);
            return (flat.sqrMagnitude() > 0.5f ? flat : Figure::Ahead()) * across + kUp * lowest;
        }

        void Remove() {
            for (Cast::Summon& part : parts) part.Remove();
            sword.Remove();
        }

        bool Crowded(const Figure::Stance& stance, Vector3 fist, Vector3 tip) {
            const Vector3 neck = stance.hips + kUp * (Figure::kNeck * stance.scale);
            const float arms = std::min(Others::Nearest(stance.Shoulder(true), stance.Fist(true)), Others::Nearest(stance.Shoulder(false), fist));
            return Others::Nearest(stance.hips, neck) < 0.5f * stance.scale || std::min(arms, Others::Nearest(fist, tip)) < 0.25f * stance.scale;
        }

        void Run() {
            if (Runtime::Now() < returns) return;
            const float scale = Cast::BodyScale();
            ::Transform* head = player->Head();
            ::Transform* hand = player->RightHand();
            const Vector3 here = head->GetPosition();
            if (look.Due(0.3)) {
                RaycastHit roof;
                room = FindWall(here, kUp, roof, 8.0f) ? roof.distance : 100.0f;
            }
            const float size = std::clamp((room - kAbove * scale) / kTall, 0.8f * scale, std::min(kSize * scale, 2.5f));
            const bool shy = Others::Nearest(here) < kShy;
            const Vector3 up = Vector3::Normalize(hand->GetForward() * 0.5f + hand->GetUp() * 0.87f);
            const Vector3 leftWay = Figure::ArmWay(true);
            const Vector3 rightWay = Figure::ArmWay(false);
            left = Chase(left, shy ? Raise(leftWay, kLowest) : leftWay);
            right = Chase(right, shy ? Raise(rightWay, kLowest) : rightWay);
            blade = Chase(blade, shy ? Raise(up, 0.0f) : up);
            const Vector3 turned = ahead + (Figure::Ahead() - ahead) * Follow(6.0f);
            ahead = Flat(turned).sqrMagnitude() > 0.5f ? Flat(turned) : Figure::Ahead();
            Figure::Stance stance;
            stance.hips = here + kUp * (kAbove * scale) - ahead * (0.9f * scale);
            stance.ahead = ahead;
            stance.scale = size;
            stance.head = head->GetRotation();
            stance.leftArm = left;
            stance.rightArm = right;
            const Vector3 fist = stance.Fist(false);
            const Vector3 pivot = fist + blade * (kSwordGrip * size);
            const Vector3 tip = pivot + blade * (kSwordTip * size);
            if (Crowded(stance, fist, tip)) {
                Remove();
                returns = Runtime::Now() + kGone;
                return;
            }
            if (colour != Options::susanooColor.Int()) {
                Remove();
                colour = Options::susanooColor.Int();
            }
            const int hue = kHues[static_cast<std::size_t>(colour)];
            const auto placed = Figure::Place(stance);
            for (std::size_t i = 0; i < kShown; ++i) {
                if (!parts[i].Have(Figure::kItems[i], placed[i].position, hue, kStrong, size)) continue;
                parts[i].prop.Resize(Prop::SizeFor(size));
                parts[i].prop.Move(placed[i].position, placed[i].rotation);
            }
            if (sword.Have(kSwordItem, pivot, hue, kStrong, size)) {
                sword.prop.Resize(Prop::SizeFor(size));
                sword.prop.Move(pivot, Wings::Turn(kUp, blade));
            }
            if (!hit.Due(0.1)) return;
            Strike::Hit([&](Vector3 position) { return Strike::Away(position, fist, tip) < kReach || Vector3::Distance(position, here) < kGuard; });
        }

        void Wake() {
            const Vector3 here = player->Head()->GetPosition();
            ahead = Figure::Ahead();
            returns = 0.0;
            colour = Options::susanooColor.Int();
            PlayEffect(kFlash, here + kUp, Quaternion());
            PlaySound(kWake, here);
        }
    }

    void Register() {
        Registry::AddToggle(Category::kJutsus, "Susanoo", "A giant with a sword stands over you and copies your arms. It strikes monsters that come close", Run, Wake, Remove)
                .supported = Prop::Supported;
    }
}
