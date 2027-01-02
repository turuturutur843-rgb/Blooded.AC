#include "CarDoor.hpp"
#include "CabinKit.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Motion.hpp"

#include <array>
#include <cmath>
#include <utility>

namespace BloodedVR {
    using namespace Game;

    namespace {
        constexpr float kDegrees = 57.29578f;
        constexpr float kBeside = 0.35f;
        constexpr float kDeepest = 4.0f;
        constexpr float kReach = 2.8f;
        constexpr float kHigh = 3.0f;
        constexpr float kExact = 0.1f;
        constexpr double kTryGap = 0.12;
        constexpr int kMostTries = 5;

        float Bearing(const Scene::Quaternion& rotation) {
            const Vector3 ahead = Scene::Turn(rotation, {0, 0, 1});
            const Vector3 up = Scene::Turn(rotation, {0, 1, 0});
            const Vector3 way = std::fabs(ahead.y) < 0.9f ? ahead : up * (ahead.y > 0.0f ? -1.0f : 1.0f);
            return std::atan2(way.x, way.z) * kDegrees;
        }

        Vector3 Head() { return player->Head()->GetPosition(); }
    }

    CarDoor::Exit CarDoor::For(int kind, float tall) {
        switch (kind) {
            case CarCabin::Bike:
            case CarCabin::Chopper: return {-0.85f, 0.85f, tall};
            case CarCabin::Truck: return {-1.2f, 2.15f, tall};
            case CarCabin::Copter: return {-1.6f, 1.7f, tall};
            case CarCabin::Plane:
            case CarCabin::Jet: return {-1.35f, 1.35f, tall};
            default: return {-1.2f, 1.85f, tall};
        }
    }

    float CarDoor::Yaw() const { return Bearing(car.rotation); }

    bool CarDoor::Near() const {
        const Vector3 way = Head() - car.position;
        return std::hypot(way.x, way.z) < kReach * car.scale && std::fabs(way.y) < kHigh * car.scale;
    }

    void CarDoor::Ask(Vector3 place) {
        asked = place;
        ++tries;
        nextTry = Runtime::Now() + kTryGap;
        player->Teleport(place);
    }

    bool CarDoor::Leave(const Scene::Pose& seat, const Exit& exit) {
        for (const float side : {exit.left, exit.right}) {
            const Vector3 spot = seat.World().Point({side, 0.0f, 0.0f});
            const Vector3 way = Flat(spot - seat.position);
            const float far = std::fabs(side) * seat.scale + kBeside;
            RaycastHit hit;
            if (FindWall(seat.position, way, hit, far) || FindWall(seat.position - kUp * (0.5f * seat.scale), way, hit, far)) continue;
            if (!FindWall(spot, kDown, hit, kDeepest * seat.scale)) continue;
            car = seat;
            target = Vector3(spot.x, hit.point.y + exit.tall * seat.scale + 0.05f, spot.z);
            at = At::Leaving;
            tries = 0;
            Ask(target);
            return true;
        }
        return false;
    }

    void CarDoor::Enter() {
        target = car.position;
        at = At::Entering;
        tries = 0;
        player->Turn(std::remainder(Yaw() - Bearing(player->Head()->GetRotation()), 360.0f));
        Ask(target);
    }

    bool CarDoor::Step() {
        if (!Moving()) return false;
        const bool entering = at == At::Entering;
        SetVelocity(entering ? player->Gravity() * -DeltaTime() : Vector3(0.0f, 0.0f, 0.0f));
        if (Runtime::Now() < nextTry) return false;
        Vector3 off = target - Head();
        if (!entering) off.y = 0.0f;
        if (tries >= kMostTries || std::sqrt(Vector3::Dot(off, off)) < kExact) {
            at = entering ? At::Inside : At::Outside;
            return true;
        }
        Ask(asked + off);
        return false;
    }
}
