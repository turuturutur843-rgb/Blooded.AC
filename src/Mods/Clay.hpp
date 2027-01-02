#pragma once

#include "Canvas.hpp"

#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace BloodedVR::Shape {
    using Canvas::Colour;

    inline constexpr float kPi = 3.14159265f;

    struct Vec {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        Vec operator+(const Vec& o) const { return {x + o.x, y + o.y, z + o.z}; }
        Vec operator-(const Vec& o) const { return {x - o.x, y - o.y, z - o.z}; }
        Vec operator*(float s) const { return {x * s, y * s, z * s}; }
    };

    inline float Dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline Vec Cross(const Vec& a, const Vec& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    inline Vec Between(const Vec& a, const Vec& b, float share) { return a + (b - a) * share; }

    inline Vec Unit(const Vec& v) {
        const float length = std::sqrt(Dot(v, v));
        return length > 1.0e-6f ? v * (1.0f / length) : Vec{0.0f, 0.0f, -1.0f};
    }

    struct Frame {
        Vec origin;
        Vec x{1.0f, 0.0f, 0.0f};
        Vec y{0.0f, 1.0f, 0.0f};
        Vec z{0.0f, 0.0f, 1.0f};

        Vec Way(const Vec& v) const { return x * v.x + y * v.y + z * v.z; }
        Vec At(const Vec& v) const { return origin + Way(v); }
        Frame Move(const Vec& v) const { return {At(v), x, y, z}; }
        Frame Pitch(float degrees) const;
        Frame Yaw(float degrees) const;
        Frame Roll(float degrees) const;
    };

    struct Finish {
        Colour base;
        float gloss = 0.2f;
        float sharp = 20.0f;
    };

    std::vector<Vec> Curve(const std::vector<Vec>& through, int steps);

    class Clay {
    public:
        using Row = std::vector<Vec>;

        Frame frame;
        std::function<void(Vec&, Colour&)> change;
        bool outside = false;
        Vec heart{0.3f, -0.62f, 0.2f};

        int Put(const Vec& at, const Vec& normal, const Finish& finish);
        void Quad(int a, int b, int c, int d);
        void Flat(const Vec& a, const Vec& b, const Vec& c, const Vec& d, const Finish& finish);
        void Wall(const Vec& a, const Vec& b, const Vec& c, const Vec& d, const Vec& out, const Finish& finish);
        void Torus(const Vec& centre, float radius, float tube, float from, float to, int around, int sides, const Finish& finish);
        void Spin(const Vec& centre, const std::vector<std::array<float, 2>>& profile, int around, const Finish& finish);
        void Rod(const Vec& from, const Vec& to, float thick, float thin, int sides, const Finish& finish);
        void Block(const Vec& centre, const Vec& half, float round, const Finish& finish);
        void Loft(const std::vector<Row>& rows, const Finish& finish);
        void Tube(const Row& path, float radius, int sides, const Finish& finish);
        void Pour(Canvas::Mesh& mesh, bool fromEye = false) const;

    private:
        std::vector<Vec> points;
        std::vector<Colour> shades;
        std::vector<std::array<int, 3>> faces;
    };
}
