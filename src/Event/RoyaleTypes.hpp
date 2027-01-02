#pragma once

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace BloodedVR::Royale {
    using BNM::Structures::Unity::Vector3;

    inline constexpr int kPoseNumbers = 16;
    inline constexpr int kShieldItem = 100;
    inline constexpr int kHealthItem = 101;
    inline constexpr int kJelly = -1;
    inline constexpr int kFell = -2;
    inline constexpr int kLeft = -3;
    inline constexpr float kFull = 100.0f;

    enum class State { Riding, Playing, Out, Throne };

    struct Held {
        int weapon = -1;
        int rank = 0;

        bool operator==(const Held&) const = default;
        bool Real() const { return weapon >= 0; }
    };

    struct Weapon {
        std::string item;
        std::string name;
        float hurt = 0.0f;
        double gap = 1.0;
        int bullets = 1;
        float spread = 0.0f;
        int mag = 1;
        double reload = 1.0;
        float reach = 100.0f;
        float speed = 0.0f;
        float splash = 0.0f;
        bool automatic = false;
    };

    struct Rank {
        std::string name;
        int hue = 0;
        int strength = 0;
        float size = 1.0f;
    };

    struct Match {
        int id = 0;
        double start = 0.0;
        std::string room;
        bool everywhere = false;
        bool mine = false;
        std::uint32_t by = 0;
        Vector3 spot{0, 0, 0};
        std::array<float, 4> bus{};
        float high = 80.0f;
        double ride = 30.0;
        std::vector<Weapon> weapons;
        std::vector<Rank> ranks;
        std::string heal;
        std::string shield;
    };

    struct Person {
        int number = 0;
        std::string name;
        int role = 0;
        std::uint32_t net = 0;
        State state = State::Out;
    };

    struct Crowd {
        std::vector<Person> people;
    };

    struct Me {
        int number = 0;
        State state = State::Out;
        float health = 0.0f;
        float shield = 0.0f;
        std::array<Held, 2> guns;
        int kills = 0;
        int by = 0;
        int hurt = 0;
        int jelly = 0;
        int place = 0;
        std::optional<std::pair<int, int>> got;
    };

    struct Circle {
        float x = 0.0f;
        float z = 0.0f;
        float radius = 0.0f;
    };

    struct Ring {
        int number = 0;
        int of = 0;
        double begin = 0.0;
        double wait = 0.0;
        double shrink = 1.0;
        Circle from;
        Circle to;
        int hurt = 0;
    };

    struct Seen {
        int number = 0;
        State state = State::Out;
        std::array<int, kPoseNumbers> pose{};
        Held gun;
    };

    struct Body {
        int number = 0;
        int health = 0;
        int shield = 0;
        int kills = 0;
    };

    struct Moment {
        double at = 0.0;
        double heard = 0.0;
        int left = 0;
        std::vector<Seen> seen;
        std::vector<Body> bodies;
    };

    struct Did {
        int number = 0;
        int hurt = 0;
        bool head = false;
        bool out = false;
        bool blocked = false;
    };

    struct Fall {
        int number = 0;
        int by = 0;
        int cause = 0;
        int left = 0;
    };

    struct Drop {
        int id = 0;
        int kind = 0;
        int rank = 0;
        Vector3 place{0, 0, 0};
    };

    struct Loot {
        int chest = -1;
        int by = 0;
        std::vector<Drop> drops;
    };

    struct Opened {
        std::vector<int> chests;
    };

    struct Gone {
        int drop = 0;
        int by = 0;
    };

    struct Ending {
        int number = 0;
        std::string name;
        int kills = 0;
        int of = 0;
    };

    using News = std::variant<Match, Crowd, Me, Ring, Moment, Did, Fall, Loot, Opened, Gone, Ending>;

    struct Hit {
        int number = 0;
        int bullets = 0;
        int heads = 0;
        int share = 100;
    };
}
