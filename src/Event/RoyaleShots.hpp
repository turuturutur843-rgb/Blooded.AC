#pragma once

#include "RoyaleArmory.hpp"
#include "RoyaleMath.hpp"
#include "RoyalePeople.hpp"

#include <deque>
#include <map>
#include <random>
#include <vector>

namespace BloodedVR::Royale {
    class Shots {
    public:
        Shots(Kit& kit, Armory& armory, const Match& match) : kit(kit), armory(armory), match(match) {}
        Shots(const Shots&) = delete;
        Shots& operator=(const Shots&) = delete;

        void Fire(int slot, const Held& gun, const Pose& muzzle, Vector3 eye, const std::vector<Target>& targets);
        void Show(const People::Fired& shot, Vector3 eye);
        void Frame(float seconds, Vector3 eye, const std::vector<Target>& targets);
        void Send();
        void Puff(Vector3 place, float size, const Color& colour, float life);

    private:
        struct Streak {
            Piece piece;
            Vector3 from{0, 0, 0};
            Vector3 way{0, 0, 1};
            Quaternion turn{0, 0, 0, 1};
            float far = 0.0f;
            float age = 0.0f;
            bool on = false;
            bool burst = false;
        };

        struct Flight {
            Piece piece;
            int weapon = 0;
            int slot = 0;
            bool mine = false;
            bool on = false;
            Vector3 place{0, 0, 0};
            Vector3 speed{0, 0, 0};
            float left = 0.0f;
            float smoke = 0.0f;
        };

        struct Cloud {
            Piece piece;
            Vector3 place{0, 0, 0};
            Color colour;
            float size = 0.1f;
            float life = 0.2f;
            float age = 0.0f;
            bool on = false;
        };

        float Luck() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(dice); }
        void Sound(const Held& gun, Vector3 place, float volume);
        void Trace(Vector3 from, Vector3 way, float far, const Color& colour, bool burst);
        void Launch(const Held& gun, int slot, const Pose& muzzle, bool mine, bool stuck);
        void Move(Flight& flight, float seconds, const std::vector<Target>& targets);
        void Explode(const Flight& flight, const std::vector<Target>& targets);
        void Add(int slot, const Strike& strike);

        Kit& kit;
        Armory& armory;
        const Match& match;
        std::minstd_rand dice{std::random_device{}()};
        std::deque<Streak> streaks;
        std::deque<Flight> flights;
        std::deque<Cloud> clouds;
        std::map<int, Hit> hits;
        int hitSlot = 0;
        double nextSend = 0.0;
    };
}
