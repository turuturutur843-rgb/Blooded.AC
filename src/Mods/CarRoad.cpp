#include "CarRoad.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::CarRoad {
    namespace {
        constexpr float kStick = 0.35f;
        constexpr float kWalkable = 0.45f;
        constexpr float kSteepest = 1.3f;
        constexpr float kDeepest = 1.2f;
        constexpr float kSpring = 9.0f;
        constexpr float kFront = 0.25f;
        constexpr float kSpare = 0.06f;
        constexpr float kPullDown = 40.0f;
        constexpr float kHeaviest = 0.35f;
        constexpr float kJumped = 4.0f;
        constexpr float kHardLanding = 3.0f;
        const Spot kDown{0.0f, -1.0f, 0.0f};

        float Follow(float rate, float seconds) { return 1.0f - std::exp(-rate * seconds); }
        float Flat(const Spot& way) { return std::hypot(way.x, way.z); }
    }

    void Road::Forget() {
        known = false;
        slope = air = rest = fall = 0.0f;
        touching = false;
    }

    Ride Road::Feel(const Body& body) {
        Ride ride;
        ride.velocity = body.velocity;
        const float wanted = Flat(asked);
        const float real = Flat(body.velocity);
        ride.actual = real;
        const Spot moved = body.position - place;
        ride.jumped = known && std::sqrt(moved.x * moved.x + moved.y * moved.y + moved.z * moved.z) > kJumped;
        if (known && !ride.jumped && wanted > 1.0f) {
            const float along = (body.velocity.x * asked.x + body.velocity.z * asked.z) / wanted;
            ride.crashed = real < wanted * 0.6f || along < wanted * 0.3f;
            ride.scraping = !ride.crashed && along < wanted * 0.96f - 0.3f;
            if (ride.crashed) ride.actual = std::max(along, 0.0f);
        }
        if (touching && fall > kHardLanding) ride.landed = std::clamp((fall - kHardLanding) / 12.0f, 0.05f, 1.0f);
        if (touching) fall = 0.0f;
        place = body.position;
        return ride;
    }

    Road::Path Road::Ahead(const Body& body, float floor, float speed, const Look& look) const {
        Path path;
        const float fast = std::fabs(speed);
        if (fast < 0.2f) return path;
        const Spot way = body.ahead * (speed < 0.0f ? -1.0f : 1.0f);
        const float foot = body.position.y - body.bottom - kSpare;
        float reach = std::clamp(0.5f * body.size + fast * 0.1f, 0.5f, 3.0f);
        const auto need = [&](float height, float distance) {
            path.slope = std::clamp((height - floor) / std::max(distance, 0.25f), -kSteepest, kSteepest);
            path.clear = std::max(path.clear, std::min((height - foot) / std::max(distance - kFront * body.size, 0.12f), kSteepest * 1.5f));
        };
        Hit hit;
        if (look(body.position, way, reach, hit)) {
            if (hit.upright > kWalkable) {
                need(hit.height, hit.distance);
                return path;
            }
            reach = hit.distance - 0.05f;
        }
        const float deep = body.bottom + body.seat + kStick * body.size + kDeepest;
        for (const float share : {0.35f, 0.7f, 1.0f}) {
            const float distance = reach * share;
            if (distance < 0.15f) continue;
            if (look(body.position + way * distance, kDown, deep, hit) && hit.upright > kWalkable) need(hit.height, distance);
            else path.slope = 0.0f;
        }
        return path;
    }

    Spot Road::Fly(const Spot& wanted) {
        slope = rest = fall = 0.0f;
        air = 1.0f;
        touching = false;
        asked = wanted;
        known = true;
        return wanted;
    }

    Spot Road::Drive(const Body& body, float speed, float slip, const Look& look, float seconds) {
        Hit floor;
        const float stick = body.bottom + body.seat + kStick * body.size;
        const bool found = look(body.position, kDown, stick + kDeepest, floor) && floor.upright > kWalkable;
        const float gap = found ? floor.distance - body.bottom : 1000.0f;
        const float drop = slope * std::fabs(speed) * 0.05f;
        rest = std::fabs(body.velocity.y) < 0.35f ? rest + seconds : 0.0f;
        const bool near = found && gap < body.seat + kStick * body.size - std::min(drop, 0.0f) && body.velocity.y < slope * std::fabs(speed) + 4.0f;
        const bool resting = !near && rest > 0.15f;
        const bool ground = near || resting;
        const float weight = known && touching ? std::clamp(asked.y - body.velocity.y, 0.0f, kHeaviest) : 0.0f;
        if (!touching && ground) fall = std::max(-body.velocity.y, 0.0f);
        touching = ground;
        air = ground ? 0.0f : air + seconds;

        Spot next = body.velocity;
        if (ground) {
            const Spot wanted = body.ahead * speed;
            const float grip = Follow(slip > 0.3f ? 9.0f : 40.0f, seconds);
            next.x += (wanted.x - next.x) * grip;
            next.z += (wanted.z - next.z) * grip;
        } else if (known) {
            next.x = asked.x;
            next.z = asked.z;
        }
        if (near) {
            const Path path = Ahead(body, floor.height, speed, look);
            slope += (path.slope - slope) * Follow(path.slope > slope ? 45.0f : 22.0f, seconds);
            const float lift = std::clamp((body.seat - gap) * kSpring, -4.0f, 7.0f);
            const float fast = std::fabs(speed);
            const float target = std::clamp(slope * fast + lift, -25.0f, 25.0f);
            next.y += weight;
            next.y = target > next.y ? next.y + (target - next.y) * Follow(32.0f, seconds) : std::max(target, next.y - kPullDown * seconds);
            if (path.clear > 0.0f) next.y = std::max(next.y, std::min(path.clear * fast, 25.0f));
        } else {
            slope += (0.0f - slope) * Follow(8.0f, seconds);
        }
        asked = next;
        known = true;
        return next;
    }
}
