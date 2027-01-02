#pragma once

#include "RoyaleField.hpp"
#include "RoyaleMath.hpp"

#include <optional>

namespace BloodedVR::Royale {
    class Trip {
    public:
        enum class Event { Jumped, Landed };

        Trip(const Match& match, const Field& field) : match(match), field(field), path(match) {}

        static bool Supported();

        void Enter(int number, bool throne);
        void Home() const;
        std::optional<Event> Tick(double time, State state, const std::optional<Ring>& ring);
        bool Rides() const;
        bool Falls() const { return step == Step::Fall; }
        bool Glides() const { return step == Step::Fall && gliding; }
        bool OnFoot() const { return step == Step::Ground; }
        bool Jumped() const { return step != Step::Bus && step != Step::Throne; }
        bool DoorsOpen(double time) const;
        Vector3 Island(double time) const;
        std::optional<Pose> Bus(double time) const;
        std::optional<Pose> Throne() const;
        std::optional<Vector3> Stand() const;

    private:
        enum class Step { Bus, Fall, Ground, Throne, Stand };

        Pose Parked() const;
        void Seat() const;
        std::optional<Event> Ride(double time, State state);
        std::optional<Event> Fall();
        void Fly() const;
        void Climb(const std::optional<Ring>& ring);
        void Watch(const std::optional<Ring>& ring);
        void StepOnStand() const;
        Vector3 StandSpot(const std::optional<Ring>& ring) const;

        const Match& match;
        const Field& field;
        Path path;
        Step step = Step::Bus;
        int number = 1;
        Vector3 homeFeet{0, 0, 0};
        Vector3 homeWay{0, 0, 1};
        bool gliding = false;
        bool landed = false;
        double fallen = 0.0;
        double outAt = 0.0;
        double again = 0.0;
        Vector3 stand{0, 0, 0};
        int watched = -1;
    };
}
