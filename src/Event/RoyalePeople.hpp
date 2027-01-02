#pragma once

#include "RoyaleArmory.hpp"
#include "RoyaleMath.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::Royale {
    Color Tint(float hue, float strength, float alpha = 1.0f);
    Color RankColour(const Match& match, int rank);

    class People {
    public:
        struct View {
            Vector3 eye{0, 0, 0};
            Vector3 island{0, 0, 0};
            std::optional<Pose> bus;
            bool marks = false;
        };

        struct Fired {
            int number = 0;
            Held gun;
            Pose muzzle;
        };

        struct Note {
            int number = 0;
            std::string name;
            Vector3 head{0, 0, 0};
            State state = State::Out;
            Body body;
        };

        People(Kit& kit, Armory& armory, const Match& match) : kit(kit), armory(armory), match(match) {}
        People(const People&) = delete;
        People& operator=(const People&) = delete;

        void Take(const Crowd& crowd, int me);
        void Take(const Moment& moment);
        void Gone(int number);
        void Frame(const View& view);
        std::vector<Fired> Shots();
        std::vector<Target> Targets() const;
        std::vector<Note> Notes() const;
        std::optional<Vector3> Head(int number) const;
        std::optional<Pose> Seated() const;
        std::string Name(int number) const;
        int Waiting() const { return static_cast<int>(people.size()); }

    private:
        struct Sample {
            double at = 0.0;
            Stance stance;
            State state = State::Out;
            Held gun;
        };

        struct Someone {
            Person person;
            Body body;
            std::deque<Sample> samples;
            State state = State::Out;
            Stance stance;
            Held gun;
            Game::Ref<Game::NetPlayer> avatar;
            bool real = false;
            bool seen = false;
            bool rides = false;
            Vector3 local{0, 0, 0};
            Vector3 place{0, 0, 0};
            float yaw = 0.0f;
            float pitch = 0.0f;
            int counted = -1;
            int waiting = 0;
            double nextShot = 0.0;
            bool dressed = false;
            Piece head;
            Piece chest;
            Piece far;
            Piece mark;
            std::array<Piece, 2> arms;
            std::array<Piece, 2> hands;
            Piece weapon;
            Held carried;
            bool carriedLeft = false;
            bool carriedReal = false;
        };

        void FindAvatars();
        bool Settle(Someone& someone, double time) const;
        bool Locate(Someone& someone, const View& view) const;
        void DrawBody(Someone& someone, float away);
        void DrawGun(Someone& someone, float away);
        void DrawMark(Someone& someone, float away, bool on);
        void Hide(Someone& someone) const;
        void Shoot(Someone& someone);
        Vector3 Palm(const Someone& someone, bool left) const;

        Kit& kit;
        Armory& armory;
        const Match& match;
        std::map<int, Someone> people;
        std::vector<Fired> fired;
        double delay = 0.0;
        bool timed = false;
        double nextLook = 0.0;
    };
}
