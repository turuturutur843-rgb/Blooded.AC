#pragma once

#include <functional>

namespace BloodedVR::CarRoad {
    struct Spot {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        Spot operator+(const Spot& o) const { return {x + o.x, y + o.y, z + o.z}; }
        Spot operator-(const Spot& o) const { return {x - o.x, y - o.y, z - o.z}; }
        Spot operator*(float s) const { return {x * s, y * s, z * s}; }
    };

    struct Hit {
        float distance = 0.0f;
        float height = 0.0f;
        float upright = 1.0f;
    };

    using Look = std::function<bool(const Spot& from, const Spot& way, float far, Hit& hit)>;

    struct Body {
        Spot position;
        Spot velocity;
        Spot ahead;
        float bottom = 0.4f;
        float seat = 0.25f;
        float size = 1.0f;
    };

    struct Ride {
        Spot velocity;
        float actual = 0.0f;
        float landed = 0.0f;
        bool crashed = false;
        bool scraping = false;
        bool jumped = false;
    };

    class Road {
    public:
        Ride Feel(const Body& body);
        Spot Drive(const Body& body, float speed, float slip, const Look& look, float seconds);
        Spot Fly(const Spot& wanted);
        void Forget();
        bool Grounded() const { return air < kCoyote; }
        float Slope() const { return slope; }

    private:
        static constexpr float kCoyote = 0.12f;

        struct Path {
            float slope = 0.0f;
            float clear = -1000.0f;
        };

        Path Ahead(const Body& body, float floor, float speed, const Look& look) const;

        Spot asked;
        Spot place;
        float slope = 0.0f;
        float air = 0.0f;
        float rest = 0.0f;
        float fall = 0.0f;
        bool known = false;
        bool touching = false;
    };
}
