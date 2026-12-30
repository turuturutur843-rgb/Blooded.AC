#include "CarShape.hpp"
#include "Clay.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::CarShape {
    using namespace Shape;

    namespace {
        constexpr float kTube = 0.082f;
        constexpr float kDial = 0.335f;
        constexpr float kSweep = 270.0f;
        constexpr float kFirst = 225.0f;
        constexpr float kRed = 0.88f;

        const Colour kLeather{0.1f, 0.1f, 0.112f, 1.0f};
        const Colour kMetal{0.36f, 0.37f, 0.41f, 1.0f};
        const Colour kPlastic{0.07f, 0.07f, 0.08f, 1.0f};
        const Colour kFace{0.03f, 0.03f, 0.045f, 1.0f};
        const Colour kWhite{0.95f, 0.95f, 0.98f, 1.0f};
        const Colour kSoft{0.6f, 0.61f, 0.66f, 1.0f};
        const Colour kWarn{0.95f, 0.16f, 0.14f, 1.0f};

        constexpr float kGripHalf = 0.72f;
        constexpr float kSpokeFrom = 0.22f;
        constexpr float kSpokeTo = 0.95f;

        float SpokeFront(float share) { return 0.12f - 0.095f * share * share * (3.0f - 2.0f * share); }

        void Spoke(Clay& clay, Clay& marks, float turn, float wide) {
            constexpr int kSteps = 9;
            constexpr float kThick = 0.06f;
            constexpr float kBevel = 0.024f;
            const Finish metal{kMetal, 0.45f, 14.0f};
            const Vec out{std::cos(turn), std::sin(turn), 0.0f};
            const Vec across{-out.y, out.x, 0.0f};
            std::array<std::array<Vec, 6>, kSteps + 1> rows;
            for (int i = 0; i <= kSteps; ++i) {
                const float share = static_cast<float>(i) / kSteps;
                const float middle = 2.0f * share - 1.0f;
                const float half = wide * (0.62f + 0.38f * middle * middle);
                const float front = SpokeFront(share);
                const Vec centre = out * (kSpokeFrom + (kSpokeTo - kSpokeFrom) * share);
                const auto at = [&](float side, float deep) { return centre + across * side + Vec{0.0f, 0.0f, front + deep}; };
                rows[static_cast<std::size_t>(i)] = {at(-half, kThick), at(-half, kBevel), at(-half + kBevel, 0.0f), at(half - kBevel, 0.0f), at(half, kBevel), at(half, kThick)};
            }
            for (std::size_t i = 0; i < kSteps; ++i) {
                for (std::size_t k = 0; k + 1 < 6; ++k) clay.Flat(rows[i][k], rows[i + 1][k], rows[i + 1][k + 1], rows[i][k + 1], metal);
            }
            const Finish hole{{0.02f, 0.02f, 0.025f, 1.0f}, 0.0f, 1.0f};
            const Finish lip{{0.62f, 0.63f, 0.68f, 1.0f}, 0.3f, 10.0f};
            for (int i = 0; i < 3; ++i) {
                const float share = 0.36f + 0.2f * static_cast<float>(i);
                const Vec centre = out * (kSpokeFrom + (kSpokeTo - kSpokeFrom) * share) + Vec{0.0f, 0.0f, SpokeFront(share)};
                const float size = wide * (0.3f - 0.035f * static_cast<float>(i));
                marks.Spin(centre + Vec{0.0f, 0.0f, -0.004f}, {{0.001f, 0.0f}, {size * 1.22f, 0.0f}}, 18, lip);
                marks.Spin(centre + Vec{0.0f, 0.0f, -0.007f}, {{0.001f, 0.0f}, {size, 0.0f}}, 18, hole);
            }
        }

        int Thousands(float redline) { return std::clamp(static_cast<int>(std::ceil(redline / 1000.0f + 0.2f)), 2, 16); }

        float DialAngle(float rpm, float redline) {
            const float share = std::clamp(rpm / (static_cast<float>(Thousands(redline)) * 1000.0f), 0.0f, 1.02f);
            return kFirst - kSweep * share;
        }

        void DrawDial(Canvas::Mesh& mesh, const Colour& accent, float redline) {
            Canvas::Painter paint(mesh, Pack::LoadFont());
            paint.unit = kDial;
            paint.originY = -kDialUp / kDial;
            paint.depth = kDialBack - 0.004f;
            constexpr float kFine = kPi / 40.0f;
            const auto radians = [](float degrees) { return degrees / 180.0f * kPi; };
            paint.Arc(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f * kPi, kFace, kFine);
            const float red = DialAngle(redline * kRed, redline);
            const float last = kFirst - kSweep;
            paint.Arc(0.0f, 0.0f, 0.9f, 0.95f, radians(red), radians(kFirst), accent, kFine);
            paint.Arc(0.0f, 0.0f, 0.88f, 0.95f, radians(last), radians(red), kWarn, kFine);
            const int most = Thousands(redline);
            const int step = most > 9 ? 2 : 1;
            for (int i = 0; i <= most * 2; ++i) {
                const float angle = radians(DialAngle(static_cast<float>(i) * 500.0f, redline));
                const bool big = i % (2 * step) == 0;
                if (!big && most > 9 && i % 2 != 0) continue;
                const float inner = big ? 0.76f : 0.82f;
                const float x = std::cos(angle);
                const float y = std::sin(angle);
                paint.Line(x * inner, y * inner, x * 0.88f, y * 0.88f, big ? 0.026f : 0.014f, static_cast<float>(i) * 500.0f > redline * kRed ? kWarn : kWhite);
                if (big) paint.Text({x * 0.62f - 0.14f, y * 0.62f - 0.11f, 0.28f, 0.22f}, std::to_string(i / 2), 0.19f, kSoft);
            }
        }
    }

    Canvas::Mesh Ring(bool yoke) {
        Clay clay;
        const Finish leather{kLeather, 0.4f, 14.0f};
        if (yoke) {
            for (const float side : {0.0f, kPi}) {
                clay.Torus({}, 1.0f, kTube * 1.12f, side - kGripHalf, side + kGripHalf, 26, 16, leather);
                for (const float end : {-kGripHalf, kGripHalf}) {
                    const float turn = side + end;
                    const Vec out{std::cos(turn), std::sin(turn), 0.0f};
                    const Vec along{-out.y * (end < 0.0f ? -1.0f : 1.0f), out.x * (end < 0.0f ? -1.0f : 1.0f), 0.0f};
                    clay.Rod(out, out + along * 0.05f, kTube * 1.12f, kTube * 0.6f, 14, leather);
                }
            }
        } else {
            clay.Torus({}, 1.0f, kTube, 0.0f, 2.0f * kPi, 80, 16, leather);
        }
        Canvas::Mesh mesh;
        clay.Pour(mesh);
        return mesh;
    }

    Canvas::Mesh Trim(const Colour& accent, bool yoke) {
        Clay clay;
        if (yoke) {
            const Finish button{{0.85f, 0.12f, 0.1f, 1.0f}, 0.4f, 12.0f};
            for (const float side : {0.0f, kPi}) {
                const float top = side == 0.0f ? kGripHalf * 0.93f : kPi - kGripHalf * 0.93f;
                const Vec at{std::cos(top), std::sin(top), 0.0f};
                clay.Rod(at + Vec{0.0f, 0.0f, -kTube}, at + Vec{0.0f, 0.0f, -kTube * 1.6f}, 0.036f, 0.032f, 12, side == 0.0f ? button : Finish{accent, 0.4f, 12.0f});
                clay.Torus({}, 1.0f, kTube * 1.17f, side - 0.05f, side + 0.05f, 5, 16, {accent, 0.35f, 16.0f});
            }
            Canvas::Mesh mesh;
            clay.Pour(mesh);
            return mesh;
        }
        constexpr float kHalf = 0.085f;
        clay.Torus({}, 1.0f, kTube * 1.05f, kPi * 0.5f - kHalf, kPi * 0.5f + kHalf, 6, 16, {accent, 0.35f, 16.0f});
        const Finish thread{Canvas::Mix(accent, kWhite, 0.25f), 0.0f, 1.0f};
        constexpr int kStitches = 72;
        constexpr float kLift = kTube * 1.03f;
        for (int i = 0; i < kStitches; ++i) {
            const float turn = 2.0f * kPi * (static_cast<float>(i) + 0.5f) / kStitches;
            const float away = std::fabs(std::remainder(turn - kPi * 0.5f, 2.0f * kPi));
            if (away < kHalf + 0.03f) continue;
            const auto at = [&](float along, float around) {
                const Vec out{std::cos(turn + along), std::sin(turn + along), 0.0f};
                return out * (1.0f - std::cos(around) * kLift) + Vec{0.0f, 0.0f, -std::sin(around) * kLift};
            };
            clay.Flat(at(-0.012f, 0.62f), at(-0.004f, 0.9f), at(0.012f, 0.9f), at(0.004f, 0.62f), thread);
        }
        Canvas::Mesh mesh;
        clay.Pour(mesh);
        return mesh;
    }

    Canvas::Mesh Spokes(const Colour& accent, bool yoke) {
        Clay spokes;
        Clay marks;
        Clay clay;
        Spoke(spokes, marks, 0.0f, 0.16f);
        Spoke(spokes, marks, kPi, 0.16f);
        if (!yoke) Spoke(spokes, marks, kPi * 1.5f, 0.14f);
        clay.Spin({}, {{0.262f, 0.078f}, {0.29f, 0.084f}, {0.312f, 0.105f}, {0.318f, 0.2f}}, 40, {kMetal, 0.5f, 12.0f});
        clay.Spin({}, {{0.24f, 0.074f}, {0.262f, 0.077f}}, 40, {accent, 0.3f, 10.0f});
        clay.Spin({}, {{0.001f, 0.036f}, {0.08f, 0.038f}, {0.15f, 0.045f}, {0.21f, 0.058f}, {0.24f, 0.073f}}, 40, {kLeather, 0.28f, 10.0f});
        Canvas::Mesh mesh;
        for (const Clay* part : {&spokes, &marks, &clay}) part->Pour(mesh);
        Canvas::Painter paint(mesh, Pack::LoadFont());
        paint.depth = 0.032f;
        paint.Text({-0.22f, -0.07f, 0.44f, 0.14f}, "BloodedVR", 0.115f, kWhite);
        return mesh;
    }

    Canvas::Mesh Base(const Colour& accent, float redline, bool gauge) {
        Clay clay;
        const Finish plastic{kPlastic, 0.18f, 12.0f};
        clay.Rod({0.0f, 0.0f, 1.35f}, {0.0f, 0.0f, 0.16f}, 0.2f, 0.17f, 24, plastic);
        clay.Rod({-0.1f, 0.05f, 0.36f}, {-0.78f, 0.13f, 0.34f}, 0.032f, 0.026f, 10, plastic);
        clay.Rod({0.1f, 0.05f, 0.36f}, {0.78f, 0.13f, 0.34f}, 0.032f, 0.026f, 10, plastic);
        clay.Rod({-0.6f, 0.108f, 0.345f}, {-0.8f, 0.132f, 0.339f}, 0.044f, 0.04f, 10, {{0.2f, 0.2f, 0.22f, 1.0f}, 0.2f, 12.0f});
        clay.Rod({0.6f, 0.108f, 0.345f}, {0.8f, 0.132f, 0.339f}, 0.044f, 0.04f, 10, {{0.2f, 0.2f, 0.22f, 1.0f}, 0.2f, 12.0f});
        Canvas::Mesh mesh;
        if (gauge) {
            const Vec middle{0.0f, kDialUp, 0.0f};
            for (const float side : {-1.0f, 1.0f}) {
                clay.Wall({side * 0.13f, 0.1f, 0.56f}, {side * 0.13f, 0.34f, 0.56f}, {side * 0.16f, 0.34f, 0.8f}, {side * 0.16f, 0.1f, 0.8f}, {side, 0.0f, -0.2f}, plastic);
            }
            clay.Wall({-0.13f, 0.1f, 0.56f}, {-0.13f, 0.34f, 0.56f}, {0.13f, 0.34f, 0.56f}, {0.13f, 0.1f, 0.56f}, {0.0f, 0.2f, -1.0f}, plastic);
            clay.Spin(middle, {{0.35f, 0.49f}, {0.385f, 0.474f}, {0.41f, 0.485f}, {0.418f, 0.52f}, {0.4f, 0.8f}}, 44, {kPlastic, 0.5f, 14.0f});
        }
        clay.Pour(mesh);
        if (gauge) DrawDial(mesh, accent, redline);
        return mesh;
    }

    Canvas::Mesh Readout(const Dial& dial, const Colour& accent) {
        Canvas::Mesh mesh;
        Canvas::Painter paint(mesh, Pack::LoadFont());
        paint.unit = kDial;
        paint.originY = -kDialUp / kDial;
        paint.depth = kDialBack - 0.007f;
        const std::string gear = dial.gear < 0 ? "R" : dial.gear == 0 ? "N" : std::to_string(dial.gear);
        const Colour bright = Canvas::Mix(accent, kWhite, 0.35f);
        if (dial.air) paint.Text({-0.42f, 0.16f, 0.84f, 0.32f}, std::to_string(dial.height) + (dial.miles ? " ft" : " m"), 0.22f, bright);
        else paint.Text({-0.25f, 0.13f, 0.5f, 0.38f}, gear, 0.36f, dial.gear < 0 ? kWarn : bright);
        paint.Text({-0.36f, -0.67f, 0.72f, 0.52f}, std::to_string(dial.speed), dial.speed > 99 ? 0.4f : 0.5f, kWhite);
        paint.Text({-0.35f, -0.9f, 0.7f, 0.22f}, dial.miles ? "mph" : "km/h", 0.18f, kSoft);
        return mesh;
    }

    Canvas::Mesh Needle() {
        Canvas::Mesh mesh;
        Canvas::Painter paint(mesh, Pack::LoadFont());
        paint.unit = kDial;
        paint.Shape({{-0.022f, 0.46f}, {0.022f, 0.46f}, {0.011f, 0.86f}, {-0.011f, 0.86f}}, kWarn);
        return mesh;
    }

    float NeedleTurn(float rpm, float redline) { return DialAngle(rpm, redline) - 90.0f; }
}
