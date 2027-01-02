#include "RoyaleTrip.hpp"
#include "Core.hpp"
#include "Motion.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Royale {
    using namespace Game;

    namespace {
        constexpr double kDoors = 4.0;
        constexpr double kLastCall = 27.0;
        constexpr double kRetry = 0.5;
        constexpr float kLift = 300.0f;
        constexpr float kSeat = 0.79f;

        float Push(float stick) {
            constexpr float kDeadZone = 0.15f;
            return std::copysign(std::max(std::fabs(stick) - kDeadZone, 0.0f) / (1.0f - kDeadZone), stick);
        }

        Vector3 Feet() {
            constexpr float kTall = 0.5f;
            constexpr float kDeep = 3.0f;
            const Vector3 head = player->Head()->GetPosition();
            const std::optional<BodyBox> box = player->Measure();
            RaycastHit hit;
            const float low = FindWall(BodyPosition(), kDown, hit, kDeep) ? hit.point.y : box ? box->centre.y - box->extents.y : head.y - kTall;
            return {head.x, low, head.z};
        }

        void Glide(Vector3 speed, float rate) { SetVelocity(Vector3::Lerp(Velocity(), speed, Follow(rate)) - player->Pull() * DeltaTime()); }
    }

    bool Trip::Supported() { return HasMethod("PlayerController", "Teleport", 3) && HasMethod("GorillaLocomotion", "Reposition", 2); }

    Pose Trip::Parked() const { return {match.spot + Vector3(0.0f, match.high + kLift, 0.0f), path.Turn(), 1.0f}; }

    bool Trip::Rides() const {
        return step == Step::Bus || (step == Step::Fall && player->Head()->GetPosition().y > match.spot.y + match.high + kLift * 0.5f);
    }

    bool Trip::DoorsOpen(double time) const { return step == Step::Bus && time >= kDoors; }

    Vector3 Trip::Island(double time) const {
        if (!Rides()) return match.spot;
        const Vector3 along = path.At(time);
        return match.spot + Vector3(-along.x, kLift, -along.z);
    }

    std::optional<Pose> Trip::Bus(double time) const {
        constexpr double kGoneAfter = 8.0;
        if (Rides()) return Parked();
        if (time > match.ride + kGoneAfter) return std::nullopt;
        return Pose{match.spot + path.At(time), path.Turn(), 1.0f};
    }

    std::optional<Pose> Trip::Throne() const {
        const std::optional<BodyBox> box = step == Step::Throne ? player->Measure() : std::nullopt;
        if (!box) return std::nullopt;
        return Pose{{box->centre.x, box->centre.y - box->extents.y - kSeat, box->centre.z}, Scene::Euler(0.0f, Angles(Scene::RigPose().rotation).y, 0.0f), 1.0f};
    }

    std::optional<Vector3> Trip::Stand() const { return step == Step::Stand ? std::optional(stand) : std::nullopt; }

    void Trip::Seat() const {
        constexpr float kAbove = 0.05f;
        const Pose bus = Parked();
        player->Place(bus.position + Scene::Turn(bus.rotation, field.Slot(number - 1) + Vector3(0.0f, kAbove, 0.0f)), path.Way());
    }

    void Trip::Enter(int next, bool throne) {
        const Vector3 ahead = Flat(player->Head()->GetForward());
        number = next;
        homeFeet = Feet();
        homeWay = ahead.sqrMagnitude() > 0.0f ? ahead : Vector3(0.0f, 0.0f, 1.0f);
        step = throne ? Step::Throne : Step::Bus;
        if (throne) player->Place(match.spot + Vector3(0.0f, 45.0f, -60.0f), {0.0f, 0.0f, 1.0f});
        else Seat();
    }

    void Trip::Home() const {
        constexpr float kStillHere = 900.0f;
        if (Vector3::Distance(player->Head()->GetPosition(), match.spot) < kStillHere) player->Place(homeFeet, homeWay);
    }

    std::optional<Trip::Event> Trip::Ride(double time, State state) {
        const Pose bus = Parked();
        const Vector3 at = Scene::Turn(Undo(bus.rotation), player->Head()->GetPosition() - bus.position);
        const bool outside = std::fabs(at.x) > 2.2f || at.z < -5.9f || at.z > 5.6f || at.y < -0.6f || at.y > 3.2f;
        const bool late = state == State::Playing || time > kLastCall;
        if (!late && time < kDoors) {
            const double now = Runtime::Now();
            if (outside && now >= again) {
                again = now + kRetry;
                Seat();
            }
            return std::nullopt;
        }
        if (!late && !outside && !(input.now.leftTrigger && input.now.rightTrigger)) return std::nullopt;
        const Vector3 along = path.At(time);
        player->Shift({along.x, -kLift, along.z});
        SetVelocity((path.to - path.from) * static_cast<float>(1.0 / path.ride));
        step = Step::Fall;
        fallen = Runtime::Now();
        return Event::Jumped;
    }

    std::optional<Trip::Event> Trip::Fall() {
        constexpr float kSunk = -14.0f;
        constexpr float kAgain = 72.0f;
        constexpr float kGlideFrom = 14.0f;
        constexpr float kLand = 0.75f;
        constexpr double kFree = 0.7;
        const Vector3 body = BodyPosition();
        const Vector3 at = body - match.spot;
        if (!landed && at.y < kSunk) {
            player->Shift({at.x * -0.35f, kAgain - at.y, at.z * -0.35f});
            SetVelocity({0.0f, 0.0f, 0.0f});
            return std::nullopt;
        }
        const std::optional<float> floor = Floor(body, kGlideFrom);
        Vector3 normal;
        const bool free = Runtime::Now() - fallen > kFree;
        gliding = floor.has_value();
        if (free && ((floor && body.y - *floor < kLand) || player->Contact(true, normal) || player->Contact(false, normal))) {
            step = Step::Ground;
            gliding = false;
            landed = true;
            return Event::Landed;
        }
        Glide(FallSpeed(player->Head()->GetForward(), Push(input.leftX), Push(input.leftY), gliding), gliding ? 5.0f : 2.5f);
        return std::nullopt;
    }

    void Trip::Fly() const {
        constexpr float kPace = 12.0f;
        constexpr float kFast = 28.0f;
        constexpr float kFar = 330.0f;
        constexpr float kLow = 2.0f;
        constexpr float kHigh = 130.0f;
        ::Transform* head = player->Head();
        const Vector3 ahead = Flat(head->GetForward());
        Vector3 speed = (ahead * Push(input.leftY) + Vector3(ahead.z, 0.0f, -ahead.x) * Push(input.leftX) + kUp * Push(input.rightY)) * (input.now.leftGrip ? kFast : kPace);
        const Vector3 at = head->GetPosition() - match.spot;
        if (std::hypot(at.x, at.z) > kFar && at.x * speed.x + at.z * speed.z > 0.0f) speed = {0.0f, speed.y, 0.0f};
        if ((at.y < kLow && speed.y < 0.0f) || (at.y > kHigh && speed.y > 0.0f)) speed.y = 0.0f;
        Glide(speed, 6.0f);
    }

    Vector3 Trip::StandSpot(const std::optional<Ring>& ring) const {
        constexpr float kSky = 140.0f;
        constexpr float kWide = 11.0f;
        constexpr float kAbove = 30.0f;
        constexpr int kLooks = 8;
        const Vector3 middle = ring ? Vector3(ring->to.x, 0.0f, ring->to.z) : Vector3(0.0f, 0.0f, 0.0f);
        float top = 0.0f;
        for (int i = 0; i <= kLooks; ++i) {
            const float angle = static_cast<float>(i) * 6.2831853f / static_cast<float>(kLooks);
            const float away = i == kLooks ? 0.0f : kWide;
            const std::optional<float> floor = Floor(match.spot + middle + Vector3(std::cos(angle) * away, kSky, std::sin(angle) * away), kSky * 1.5f);
            if (floor) top = std::max(top, *floor - match.spot.y);
        }
        return middle + Vector3(0.0f, top + kAbove, 0.0f);
    }

    void Trip::StepOnStand() const {
        constexpr float kAround = 10.5f;
        constexpr float kAbove = 0.75f;
        constexpr float kApart = 0.9f;
        const float angle = static_cast<float>(number) * kApart;
        const Vector3 side(std::cos(angle), 0.0f, std::sin(angle));
        player->Place(match.spot + stand + side * kAround + Vector3(0.0f, kAbove, 0.0f), -side);
    }

    void Trip::Climb(const std::optional<Ring>& ring) {
        stand = StandSpot(ring);
        watched = ring ? ring->number : -1;
        step = Step::Stand;
        again = Runtime::Now() + kRetry;
        StepOnStand();
    }

    void Trip::Watch(const std::optional<Ring>& ring) {
        constexpr float kBelow = 3.0f;
        constexpr float kFar = 18.0f;
        if (ring && ring->number != watched) {
            const Vector3 next = StandSpot(ring);
            player->Shift(next - stand);
            stand = next;
            watched = ring->number;
            return;
        }
        const Vector3 at = player->Head()->GetPosition() - match.spot - stand;
        const double now = Runtime::Now();
        if (now < again || (at.y > -kBelow && std::hypot(at.x, at.z) < kFar)) return;
        again = now + kRetry;
        StepOnStand();
    }

    std::optional<Trip::Event> Trip::Tick(double time, State state, const std::optional<Ring>& ring) {
        constexpr double kStay = 1.6;
        constexpr float kFastFall = -9.0f;
        constexpr float kHigh = 7.0f;
        if (player->Held()) return std::nullopt;
        const double now = Runtime::Now();
        if (state == State::Out && step != Step::Stand && step != Step::Throne) {
            if (outAt == 0.0) outAt = now + kStay;
            if (now >= outAt) Climb(ring);
            return std::nullopt;
        }
        if (step == Step::Bus) return Ride(time, state);
        if (step == Step::Fall) return Fall();
        if (step == Step::Throne) Fly();
        else if (step == Step::Stand) Watch(ring);
        else if (Velocity().y < kFastFall && !Floor(BodyPosition(), kHigh)) {
            step = Step::Fall;
            fallen = now;
        }
        return std::nullopt;
    }
}
