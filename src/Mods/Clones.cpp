#include "Clones.hpp"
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
#include <optional>

namespace BloodedVR::Clones {
    using namespace Game;

    namespace {
        constexpr int kPuff = 68;
        constexpr int kPoof = 630;
        constexpr float kTouch = 1.1f;
        constexpr float kRoom = 2.2f;
        constexpr float kStanding = Figure::kHips + Figure::kNeck;
        constexpr double kGone = 5.0;

        struct Clone {
            std::array<Cast::Summon, Figure::kParts> parts;
            Vector3 feet;
            Pace guard;
            float stride = 0.0f;
            double returns = 0.0;
            bool here = false;
            bool standing = false;
        };

        std::array<Clone, 4> clones;

        void Clear(Clone& clone) {
            for (Cast::Summon& part : clone.parts) part.Remove();
            clone.here = false;
            clone.standing = false;
        }

        void Pop(Clone& clone) {
            const Vector3 middle = clone.feet + kUp * 0.8f;
            PlayEffect(kPuff, clone.feet, Quaternion());
            PlaySound(kPoof, middle);
            Clear(clone);
            clone.returns = Runtime::Now() + kGone;
        }

        std::optional<Vector3> Ground(std::size_t index) {
            constexpr float kSides[] = {1.3f, -1.3f, 2.4f, -2.4f};
            constexpr float kBacks[] = {-0.2f, -0.2f, -0.8f, -0.8f};
            const float scale = Cast::BodyScale();
            const Vector3 head = player->Head()->GetPosition();
            const Vector3 ahead = Figure::Ahead();
            const Vector3 path = (Vector3(ahead.z, 0.0f, -ahead.x) * kSides[index] + ahead * kBacks[index]) * scale;
            const float far = path.magnitude();
            const Vector3 way = path / far;
            RaycastHit hit;
            const float free = FindWall(head, way, hit, far + 0.4f) ? hit.distance - 0.4f : far;
            if (free < 0.6f || !FindWall(head + way * free, kDown, hit, 4.0f * scale)) return std::nullopt;
            return hit.point;
        }

        void Move(Clone& clone) {
            Figure::Stance stance;
            const float tall = player->Head()->GetPosition().y - clone.feet.y;
            stance.scale = std::clamp(tall / kStanding, 0.35f, 1.2f);
            stance.hips = clone.feet + kUp * (Figure::kHips * stance.scale);
            stance.ahead = Figure::Ahead();
            stance.head = player->Head()->GetRotation();
            stance.leftArm = Figure::ArmWay(true);
            stance.rightArm = Figure::ArmWay(false);
            stance.stride = clone.stride;
            const auto placed = Figure::Place(stance);
            for (std::size_t i = 0; i < Figure::kParts; ++i) {
                if (!clone.parts[i].Have(Figure::kItems[i], placed[i].position, 0, 0, stance.scale)) continue;
                clone.parts[i].prop.Resize(Prop::SizeFor(stance.scale));
                clone.parts[i].prop.Move(placed[i].position, placed[i].rotation);
            }
        }

        void Walk(Clone& clone, Vector3 spot) {
            constexpr float kSteps = 3.5f;
            const Vector3 path = (spot - clone.feet) * Follow(10.0f);
            clone.feet = Vector3::Distance(spot, clone.feet) > 4.0f ? spot : clone.feet + path;
            const float fast = std::min(path.magnitude() / DeltaTime(), 6.0f);
            const float swing = std::sin(static_cast<float>(std::fmod(Runtime::Now() * kSteps, 1.0)) * 6.2831853f);
            clone.stride += (swing * std::min(fast * 0.25f, 0.7f) - clone.stride) * Follow(12.0f);
        }

        void Update(Clone& clone, std::size_t index) {
            if (Runtime::Now() < clone.returns) return;
            const std::optional<Vector3> spot = Ground(index);
            if (!spot) {
                if (clone.here) Clear(clone);
                return;
            }
            const Vector3 chest = *spot + kUp * 0.8f;
            if (!clone.here) {
                if (Others::Nearest(chest) < kRoom) return;
                clone.here = true;
                clone.feet = *spot;
                PlayEffect(kPuff, *spot, Quaternion());
                PlaySound(kPoof, chest);
            }
            Walk(clone, *spot);
            if (Others::Nearest(clone.feet + kUp * 0.8f) < kTouch) {
                Pop(clone);
                return;
            }
            if (clone.guard.Due(0.15) && Strike::Around(clone.feet + kUp * 0.8f, 1.8f) > 0) {
                Pop(clone);
                return;
            }
            Move(clone);
        }

        void Run() {
            const std::size_t count = static_cast<std::size_t>(Options::cloneCount.Int());
            for (std::size_t i = 0; i < clones.size(); ++i) {
                if (i < count) Update(clones[i], i);
                else if (clones[i].here) Pop(clones[i]);
            }
        }

        void Stop() {
            for (Clone& clone : clones) {
                if (clone.here) Pop(clone);
                clone.returns = 0.0;
            }
        }
    }

    void Register() {
        Registry::AddToggle(Category::kJutsus, "Shadow Clones", "Clones stand next to you and copy your moves. They hit monsters and poof away when touched", Run, {}, Stop)
                .supported = Prop::Supported;
    }
}
