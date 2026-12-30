#include "CabinKit.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace BloodedVR::CarCabin {
    namespace {
        using Points = std::vector<std::array<float, 2>>;

        const Finish kPanel{{0.085f, 0.09f, 0.1f, 1.0f}, 0.08f, 10.0f};
        const Finish kBlade{{0.13f, 0.13f, 0.14f, 1.0f}, 0.3f, 14.0f};
        const Finish kYellow{{0.95f, 0.76f, 0.1f, 1.0f}, 0.2f, 12.0f};

        Points Clip(const Points& shape, float a, float b, float c) {
            Points kept;
            for (std::size_t i = 0; i < shape.size(); ++i) {
                const auto& from = shape[i];
                const auto& to = shape[(i + 1) % shape.size()];
                const float first = a * from[0] + b * from[1] - c;
                const float second = a * to[0] + b * to[1] - c;
                if (first <= 0.0f) kept.push_back(from);
                if ((first <= 0.0f) == (second <= 0.0f)) continue;
                const float share = first / (first - second);
                kept.push_back({from[0] + (to[0] - from[0]) * share, from[1] + (to[1] - from[1]) * share});
            }
            return kept;
        }

        void Horizon(Painter& paint, const Canvas::Rect& area, int pitch, int bank) {
            const float roll = -static_cast<float>(bank) * kPi / 180.0f;
            const float x = area.MidX();
            const float y = area.MidY();
            const float step = area.h / 60.0f;
            const Vec up{std::sin(roll), std::cos(roll), 0.0f};
            const Vec along{up.y, -up.x, 0.0f};
            const float lift = -static_cast<float>(pitch) * step;
            const Points box = {{area.x, area.y}, {area.Right(), area.y}, {area.Right(), area.Bottom()}, {area.x, area.Bottom()}};
            const float line = up.x * x + up.y * y + lift;
            paint.Shape(box, {0.13f, 0.42f, 0.82f, 1.0f});
            const Points ground = Clip(box, up.x, up.y, line);
            const float depth = paint.depth;
            paint.depth = depth - 0.0006f;
            if (ground.size() > 2) paint.Shape(ground, {0.4f, 0.25f, 0.11f, 1.0f});
            const Points edge = Clip(Clip(box, up.x, up.y, line + 0.0012f), -up.x, -up.y, -line + 0.0012f);
            paint.depth = depth - 0.0012f;
            if (edge.size() > 2) paint.Shape(edge, kWhite);
            for (const int mark : {-20, -10, 10, 20}) {
                const float away = lift + static_cast<float>(mark) * step;
                if (std::fabs(away) > area.h * 0.36f) continue;
                const float half = std::abs(mark) == 20 ? 0.022f : 0.013f;
                const Vec at{x + up.x * away, y + up.y * away, 0.0f};
                paint.Line(at.x - along.x * half, at.y - along.y * half, at.x + along.x * half, at.y + along.y * half, 0.0014f, kWhite);
            }
            paint.depth = depth - 0.0018f;
            for (const float side : {-1.0f, 1.0f}) {
                paint.Line(x + side * 0.018f, y, x + side * 0.042f, y, 0.0036f, kAmber);
                paint.Line(x + side * 0.018f, y, x + side * 0.018f, y - 0.007f, 0.0036f, kAmber);
            }
            paint.Disc(x, y, 0.0028f, kAmber);
        }

        const char* Compass(int heading) {
            constexpr const char* names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            return names[((heading % 360 + 360 + 22) / 45) % 8];
        }
    }

    void Cabin::Pane(int rows, int columns, const Colour& tint, float shine, const std::function<Vec(float, float)>& at) {
        const Pack::Font& font = Pack::LoadFont();
        for (int row = 0; row < rows; ++row) {
            for (int i = 0; i < columns; ++i) {
                const auto corner = [&](int r, int k) { return at(static_cast<float>(r) / static_cast<float>(rows), static_cast<float>(k) / static_cast<float>(columns)); };
                const int first = static_cast<int>(glass.positions.size() / 3);
                const float glint = shine * (0.55f + 0.45f * std::max(0.0f, std::sin(static_cast<float>(i) * 0.7f + static_cast<float>(row) * 0.9f)));
                for (const Vec& point : {corner(row, i), corner(row, i + 1), corner(row + 1, i + 1), corner(row + 1, i)}) {
                    const Vec moved = Bend(point, fit);
                    glass.positions.insert(glass.positions.end(), {moved.x, moved.y, moved.z});
                    glass.uvs.insert(glass.uvs.end(), {font.white[0], font.white[1]});
                    glass.colours.insert(glass.colours.end(), {tint[0], tint[1], tint[2], glint});
                }
                glass.triangles.insert(glass.triangles.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
            }
        }
    }

    void Cabin::Wing(float side, const Foil& root, const Foil& tip, const Finish& finish, const Finish& end) {
        const auto ring = [&](const Foil& foil) {
            constexpr std::array<std::array<float, 2>, 9> shape{{{1.0f, 0.0f}, {0.93f, 0.5f}, {0.7f, 0.95f}, {0.35f, 0.7f}, {0.0f, 0.0f}, {0.35f, -0.35f}, {0.7f, -0.5f}, {0.93f, -0.32f}, {1.0f, 0.0f}}};
            Clay::Row row;
            for (const auto& [along, up] : shape) row.push_back({side * foil.out, foil.up + up * foil.thick, foil.back + (foil.front - foil.back) * along});
            return row;
        };
        const auto mix = [&](float share) {
            return Foil{root.out + (tip.out - root.out) * share, root.up + (tip.up - root.up) * share, root.front + (tip.front - root.front) * share,
                        root.back + (tip.back - root.back) * share, root.thick + (tip.thick - root.thick) * share};
        };
        body.frame = {};
        std::vector<Clay::Row> inner;
        for (const float share : Steps(0.0f, 0.82f, 8)) inner.push_back(ring(mix(share)));
        body.Loft(inner, finish);
        body.Loft({ring(mix(0.82f)), ring(mix(0.91f)), ring(mix(1.0f))}, end);
        const Foil last = mix(1.0f);
        const float middle = (last.front + last.back) * 0.5f;
        body.Loft({ring(last), Clay::Row(9, Vec{side * (last.out + 0.03f), last.up, middle})}, end);
    }

    void Cabin::Spinner(int blades, float radius, float wide, bool upright) {
        rotor.change = {};
        turnsUpright = upright;
        const Frame flat = upright ? Frame{{0, 0, 0}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}} : Frame{};
        for (int i = 0; i < blades; ++i) {
            rotor.frame = flat.Roll(360.0f * static_cast<float>(i) / static_cast<float>(blades));
            const auto row = [&](float share, float twist) {
                const float half = wide * (upright ? 1.0f : 0.55f + 0.9f * share * (1.25f - share));
                const float lean = twist * kPi / 180.0f;
                const float y = radius * share;
                return Clay::Row{{-half * std::cos(lean), y, -half * std::sin(lean)}, {-half * 0.2f, y, -0.012f}, {half * std::cos(lean), y, half * std::sin(lean)}};
            };
            const float steep = upright ? 6.0f : 38.0f;
            std::vector<Clay::Row> rows;
            for (const float share : Steps(0.06f, 0.88f, 7)) rows.push_back(row(share, steep * (1.2f - share)));
            rotor.Loft(rows, kBlade);
            rotor.Loft({row(0.88f, steep * 0.32f), row(1.0f, steep * 0.2f)}, kYellow);
        }
        rotor.frame = flat;
        if (upright) {
            rotor.Spin({}, {{0.001f, -0.1f}, {0.06f, -0.09f}, {0.09f, -0.03f}, {0.09f, 0.06f}, {0.045f, 0.09f}, {0.045f, 0.5f}}, 18, kSteel);
        } else {
            rotor.Spin({}, {{0.13f, -0.09f}, {0.14f, 0.0f}, {0.125f, 0.09f}, {0.085f, 0.19f}, {0.03f, 0.25f}, {0.001f, 0.26f}}, 24, {accent, 0.7f, 16.0f});
        }
        const Pack::Font& font = Pack::LoadFont();
        constexpr int kAround = 72;
        const std::array<float, 5> rings{0.12f, 0.45f, 0.8f, 0.9f, 1.0f};
        for (int i = 0; i <= kAround; ++i) {
            const float turn = 2.0f * kPi * static_cast<float>(i) / kAround;
            const float near = std::fabs(std::remainder(turn, 2.0f * kPi / static_cast<float>(blades))) * static_cast<float>(blades) / kPi;
            const float dense = (upright ? 0.05f : 0.09f) + (upright ? 0.06f : 0.17f) * std::pow(1.0f - near, 2.0f);
            for (std::size_t k = 0; k < rings.size(); ++k) {
                const Vec at = flat.At({std::sin(turn) * radius * rings[k], std::cos(turn) * radius * rings[k], 0.0f});
                const bool tip = k >= 3;
                haze.positions.insert(haze.positions.end(), {at.x, at.y, at.z});
                haze.uvs.insert(haze.uvs.end(), {font.white[0], font.white[1]});
                const Colour shade = tip ? Colour{0.95f, 0.8f, 0.3f, dense * (k == 3 ? 1.0f : 0.8f)} : Colour{0.7f, 0.72f, 0.76f, dense * (k == 0 ? 1.2f : 1.0f)};
                haze.colours.insert(haze.colours.end(), shade.begin(), shade.end());
            }
        }
        const int wideRow = static_cast<int>(rings.size());
        for (int i = 0; i < kAround; ++i) {
            for (int k = 0; k + 1 < wideRow; ++k) {
                const int a = i * wideRow + k;
                haze.triangles.insert(haze.triangles.end(), {a, a + 1, a + wideRow + 1, a, a + wideRow + 1, a + wideRow});
            }
        }
    }

    void Cabin::Bezel(const Vec& foot, float thick) {
        const Frame screen = ScreenPlace();
        body.frame = screen;
        body.Block({0, 0, 0.012f}, {0.194f, 0.124f, 0.012f}, 0.008f, {{0.07f, 0.075f, 0.085f, 1.0f}, 0.35f, 14.0f});
        for (int i = 0; i < 6; ++i) {
            for (const float y : {-0.116f, 0.116f}) body.Block({-0.13f + 0.052f * static_cast<float>(i), y, -0.001f}, {0.015f, 0.0045f, 0.003f}, 0.002f, kSteel);
        }
        body.frame = {};
        body.Rod(screen.At({0, -0.03f, 0.016f}), foot, thick, thick * 1.2f, 12, kPlastic);
    }

    void Cabin::Switches(const Frame& panel, float wide, float high, int rows, int columns) {
        body.frame = panel;
        body.Block({0, 0, 0.012f}, {wide * 0.5f, high * 0.5f, 0.012f}, 0.006f, kPanel);
        const Colour tips[] = {kRed, kWhite, kAmber, kWhite, kGreen, kWhite};
        for (int row = 0; row < rows; ++row) {
            for (int i = 0; i < columns; ++i) {
                const float x = wide * ((static_cast<float>(i) + 0.5f) / static_cast<float>(columns) - 0.5f);
                const float y = high * ((static_cast<float>(row) + 0.5f) / static_cast<float>(rows) - 0.5f);
                const int pick = row * columns + i;
                const Frame top = panel.Move({0, 0, -0.0012f});
                if (pick % 4 == 3) Knob(top, x, y, 0.014f, kSteel);
                else if (pick % 5 == 2) Button(top, x, y, 0.024f, 0.018f, {tips[pick % 6], 0.35f, 12.0f}, 0.005f);
                else Toggle(top, x, y, pick % 3 != 0, tips[pick % 6]);
            }
        }
        body.frame = {};
    }

    void Cabin::MakePlane() {
        Shell();
        Roof();
        Dash({{{{-0.178f, 1.03f}, {-0.182f, 0.86f}, {-0.19f, 0.71f}, {-0.2f, 0.66f}}, skin.dash}, {{{-0.2f, 0.664f}, {-0.3f, 0.668f}, {-0.43f, 0.674f}, {-0.47f, 0.688f}}, kPanel},
              {{{-0.468f, 0.684f}, {-0.5f, 0.7f}, {-0.53f, 0.78f}}, skin.trim}}, 0.02f, 0.012f);
        const Frame panel = Place({0.0f, -0.34f, 0.664f});
        const float shares[] = {0.35f, 0.6f, 0.2f, 0.75f};
        const char* names[] = {"OIL", "FUEL", "TEMP", "AMP"};
        for (int i = 0; i < 4; ++i) Gauge(panel.Move({i % 2 == 0 ? -0.3f : -0.405f, i < 2 ? 0.075f : -0.04f, 0.0f}), 0.041f, kSteel, shares[i], names[i]);
        Switches(panel.Move({0.36f, -0.105f, -0.006f}), 0.24f, 0.07f, 1, 6);
        Bezel({0.34f, -0.34f, 0.69f}, 0.03f);
        body.frame = {};
        stick.frame = Place(stickAt);
        stick.Rod({0, -0.02f, 0}, {0, 0.14f, 0}, 0.007f, 0.006f, 8, kSteel);
        stick.Block({0, 0.155f, 0}, {0.022f, 0.018f, 0.018f}, 0.016f, {{0.05f, 0.05f, 0.055f, 1.0f}, 0.4f, 12.0f});
        body.Block({stickAt.x, stickAt.y - 0.05f, stickAt.z}, {0.045f, 0.045f, 0.11f}, 0.012f, kPanel);
        body.Block({stickAt.x, -0.5f * fit.floor + 0.5f * stickAt.y - 0.03f, stickAt.z + 0.02f}, {0.035f, 0.5f * (fit.floor + stickAt.y), 0.07f}, 0.012f, skin.lower);
        Mark(Frame{{stickAt.x - 0.052f, stickAt.y - 0.03f, stickAt.z}, {0, 0, -1}, {0, 1, 0}, {1, 0, 0}}, [&](Painter& paint) { paint.Text({-0.09f, -0.012f, 0.18f, 0.024f}, "POWER", 0.018f, kWhite); });

        const float middle = (room.left + room.right) * 0.5f;
        std::vector<Clay::Row> nose;
        std::vector<Clay::Row> stripe;
        for (const float z : Steps(1.04f, 1.6f, 8)) {
            const float share = (z - 1.04f) / 0.56f;
            const float wide = 0.5f - 0.24f * Soft(0.0f, 1.15f, share);
            const float high = 0.3f - 0.05f * share;
            const float up = -0.49f + 0.02f * share;
            const auto arch = [&](float turn) { return Vec{middle + std::cos(turn) * wide, up + std::sin(turn) * high, z}; };
            Clay::Row row;
            for (int i = 0; i <= 26; ++i) row.push_back(arch(-0.6f + (kPi + 1.2f) * static_cast<float>(i) / 26.0f));
            nose.push_back(row);
            Clay::Row band;
            for (int i = 0; i <= 4; ++i) {
                const float turn = kPi * 0.5f - 0.17f + 0.34f * static_cast<float>(i) / 4.0f;
                band.push_back(arch(turn) + Vec{0.0f, 0.002f, 0.0f});
            }
            stripe.push_back(band);
        }
        body.Loft(nose, skin.paint);
        body.Loft(stripe, {accent, 0.6f, 16.0f});
        body.frame = Place({middle, -0.47f, 1.6f});
        body.Spin({}, {{0.27f, 0.0f}, {0.25f, 0.035f}, {0.12f, 0.05f}}, 28, {{0.2f, 0.2f, 0.22f, 1.0f}, 0.4f, 12.0f});
        for (const float side : {-1.0f, 1.0f}) {
            body.frame = Place({middle + side * 0.25f, -0.66f, 1.35f});
            body.Rod({0, 0, 0.12f}, {side * 0.06f, -0.12f, 0.02f}, 0.026f, 0.026f, 10, kSteel);
        }
        body.frame = {};
        const Finish end{accent, 0.6f, 16.0f};
        for (const float side : {-1.0f, 1.0f}) {
            Wing(side, {0.3f, 0.32f, 0.5f, -0.62f, 0.075f}, {3.3f, 0.42f, 0.42f, -0.52f, 0.045f}, skin.paint, end);
            body.Rod({side * 1.75f, 0.33f, 0.18f}, {middle + side * 0.56f, -0.66f, 0.22f}, 0.018f, 0.022f, 10, skin.paint);
            body.Rod({side * 1.75f, 0.33f, -0.24f}, {middle + side * 0.56f, -0.66f, 0.1f}, 0.014f, 0.018f, 10, skin.paint);
            const Vec wheel{middle + side * 0.95f, -fit.floor - 0.26f, 0.72f};
            body.Rod({middle + side * 0.5f, -fit.floor + 0.12f, 0.62f}, wheel, 0.026f, 0.02f, 10, skin.paint);
            body.frame = {wheel, {0, 0, 1}, {0, 1, 0}, {-1, 0, 0}};
            body.Torus({}, 0.13f, 0.07f, 0.0f, 2.0f * kPi, 28, 12, kRubber);
            body.Spin({}, {{0.001f, -0.03f}, {0.05f, -0.03f}, {0.075f, 0.0f}, {0.05f, 0.03f}, {0.001f, 0.03f}}, 18, end);
            body.frame = {};
        }
        rotorAt = {middle, -0.47f, 1.72f};
        Spinner(2, 0.78f, 0.075f, false);
        Pane(6, 12, {0.75f, 0.87f, 0.95f, 1.0f}, 0.07f, [&](float up, float across) {
            const float side = across * 2.0f - 1.0f;
            return Vec{middle + side * (0.5f - 0.05f * up), room.dash + (room.roof - room.dash) * up, room.cowl - 0.03f - (room.cowl - room.header - 0.05f) * std::pow(up, 1.15f) - 0.05f * side * side};
        });
        Seat(0.0f, false);
        Belt(0.0f);
        Pedals();
        Guard();
    }

    void Cabin::MakeJet() {
        Shell();
        Dash({{{{-0.178f, 1.03f}, {-0.182f, 0.86f}, {-0.19f, 0.71f}, {-0.2f, 0.66f}}, skin.dash}, {{{-0.2f, 0.664f}, {-0.3f, 0.67f}, {-0.46f, 0.69f}}, kPanel}, {{{-0.46f, 0.686f}, {-0.52f, 0.72f}, {-0.56f, 0.8f}}, skin.lower}}, 0.02f, 0.012f);
        const float middle = (room.left + room.right) * 0.5f;
        const Frame panel = Place({0.0f, -0.34f, 0.66f});
        const char* names[] = {"ENG", "FUEL", "HYD", "OXY"};
        const float shares[] = {0.7f, 0.55f, 0.4f, 0.65f};
        for (int i = 0; i < 4; ++i) Gauge(panel.Move({i % 2 == 0 ? -0.31f : -0.41f, i < 2 ? 0.075f : -0.035f, 0.0f}), 0.038f, kPlastic, shares[i], names[i], kBlack, {0.6f, 1.0f, 0.7f, 1.0f});
        Bezel({0.33f, -0.36f, 0.7f}, 0.034f);
        for (const float side : {room.left, room.right}) {
            const float in = side < 0.0f ? 1.0f : -1.0f;
            body.frame = {};
            body.Block({side + in * 0.09f, -0.62f, 0.08f}, {0.075f, 0.09f, 0.42f}, 0.012f, skin.lower);
            Switches(Frame{{side + in * 0.09f, -0.522f, 0.22f}, {1, 0, 0}, {0, 0.12f, 0.993f}, {0, -0.993f, 0.12f}}, 0.12f, 0.2f, 4, 3);
            Switches(Frame{{side + in * 0.09f, -0.522f, -0.02f}, {1, 0, 0}, {0, 0.05f, 0.9987f}, {0, -0.9987f, 0.05f}}, 0.12f, 0.2f, 4, 3);
        }
        stick.frame = Place(stickAt);
        stick.Rod({0, -0.02f, 0}, {0, 0.1f, 0}, 0.01f, 0.01f, 8, kSteel);
        stick.Block({0, 0.125f, 0.01f}, {0.026f, 0.034f, 0.045f}, 0.022f, {{0.06f, 0.06f, 0.066f, 1.0f}, 0.35f, 12.0f});
        stick.Block({0.0f, 0.152f, -0.015f}, {0.008f, 0.006f, 0.008f}, 0.005f, {kRed, 0.4f, 12.0f});

        const Finish hoop{{0.28f, 0.3f, 0.33f, 1.0f}, 0.4f, 12.0f};
        const float half = (room.right - room.left) * 0.5f;
        const auto canopy = [&](float along, float around) {
            const float turn = kPi * around;
            const float z = -0.7f + 1.72f * along;
            const float high = (0.52f - 0.16f * std::pow(std::fabs(along - 0.42f) * 1.7f, 2.0f)) * (1.0f - 0.72f * Soft(0.62f, 1.0f, along));
            const float wide = half * (1.0f - 0.12f * Soft(0.7f, 1.0f, along));
            return Vec{middle - std::cos(turn) * wide, room.belt + 0.01f + std::sin(turn) * high, z};
        };
        for (const float along : {0.0f, 0.66f}) {
            Clay::Row arch;
            for (int i = 0; i <= 28; ++i) arch.push_back(canopy(along, static_cast<float>(i) / 28.0f));
            body.frame = {};
            body.Tube(arch, along > 0.0f ? 0.017f : 0.028f, 10, hoop);
        }
        for (const float side : {0.0f, 1.0f}) {
            Clay::Row rail;
            for (const float along : Steps(0.0f, 1.0f, 12)) rail.push_back(canopy(along, side));
            body.Tube(rail, 0.018f, 8, hoop);
        }
        Pane(16, 22, {0.8f, 0.88f, 0.9f, 1.0f}, 0.075f, canopy);

        const Frame view = Place({0.0f, 0.04f, 0.74f}).Pitch(-18.0f);
        for (const float side : {-0.128f, 0.128f}) {
            body.frame = {};
            body.Rod({side, -0.19f, 0.78f}, view.At({side, -0.03f, 0.0f}), 0.006f, 0.005f, 8, kPlastic);
        }
        Glass(view, [&](Painter& paint) {
            const Colour green{0.3f, 1.0f, 0.45f, 0.95f};
            paint.Box({-0.126f, -0.075f, 0.252f, 0.15f}, 0.012f, {0.45f, 0.95f, 0.6f, 0.11f});
            paint.depth = -0.0008f;
            paint.Arc(0.0f, 0.0f, 0.018f, 0.0198f, 0.0f, 2.0f * kPi, green, 0.2f);
            paint.Disc(0.0f, 0.0f, 0.0018f, green);
            for (const float side : {-1.0f, 1.0f}) {
                paint.Line(side * 0.03f, 0.0f, side * 0.06f, 0.0f, 0.0014f, green);
                paint.Line(side * 0.034f, 0.036f, side * 0.052f, 0.036f, 0.0012f, green);
                paint.Line(side * 0.034f, -0.036f, side * 0.052f, -0.036f, 0.0012f, green);
            }
            paint.Line(0.0f, 0.03f, 0.0f, 0.045f, 0.0014f, green);
        });

        std::vector<Clay::Row> nose;
        for (const float z : Steps(1.02f, 3.3f, 14)) {
            const float share = (z - 1.02f) / 2.28f;
            const float size = std::sqrt(std::max(1.0f - share, 0.0f)) * (1.0f - 0.25f * share);
            Clay::Row row;
            for (int i = 0; i <= 26; ++i) {
                const float turn = -0.7f + (kPi + 1.4f) * static_cast<float>(i) / 26.0f;
                row.push_back({middle + std::cos(turn) * (half * 1.02f * size + 0.012f), -0.49f - 0.06f * share + std::sin(turn) * (0.31f * size + 0.012f), z});
            }
            nose.push_back(row);
        }
        body.frame = {};
        body.Loft(nose, skin.paint);
        body.Rod({middle, -0.55f, 3.24f}, {middle, -0.56f, 3.6f}, 0.014f, 0.006f, 8, kSteel);
        for (const float side : {-1.0f, 1.0f}) {
            body.Block({middle + side * (half + 0.2f), -0.56f, -0.55f}, {0.17f, 0.2f, 0.75f}, 0.05f, skin.paint);
            body.frame = Place({middle + side * (half + 0.2f), -0.56f, 0.21f});
            body.Block({0, 0, 0}, {0.13f, 0.16f, 0.004f}, 0.003f, kHole);
            Wing(side, {half + 0.3f, -0.56f, -0.05f, -2.3f, 0.05f}, {3.1f, -0.54f, -1.75f, -2.35f, 0.022f}, skin.paint, {accent, 0.5f, 14.0f});
            body.Rod({side * 3.14f, -0.54f, -2.3f}, {side * 3.14f, -0.54f, -1.35f}, 0.045f, 0.045f, 12, {kWhite, 0.4f, 12.0f});
            body.Rod({side * 3.14f, -0.54f, -1.35f}, {side * 3.14f, -0.54f, -1.15f}, 0.045f, 0.006f, 12, {kRed, 0.4f, 12.0f});
            body.Wall({middle + side * 0.62f, -0.4f, -2.1f}, {middle + side * 0.62f, -0.4f, -3.3f}, {middle + side * 0.86f, 0.75f, -3.4f}, {middle + side * 0.86f, 0.75f, -2.95f}, {-side, 0.2f, 0.4f}, skin.paint);
        }
        body.frame = {};
        std::vector<Clay::Row> spine;
        for (const float z : Steps(-0.72f, -3.3f, 8)) {
            const float share = (-0.72f - z) / 2.58f;
            Clay::Row row;
            for (int i = 0; i <= 16; ++i) {
                const float turn = kPi * static_cast<float>(i) / 16.0f;
                row.push_back({middle + std::cos(turn) * (half + 0.1f), -0.45f + std::sin(turn) * (0.42f - 0.2f * share), z});
            }
            spine.push_back(row);
        }
        body.Loft(spine, skin.paint);
        body.frame = Place({0.0f, -0.62f, 0.2f}).Pitch(-60.0f);
        body.Torus({}, 0.04f, 0.007f, 0.0f, 2.0f * kPi, 22, 8, kYellow);
        body.frame = {};
        Seat(0.0f, true);
        Belt(0.0f);
        Pedals();
        Guard();
    }

    void Cabin::MakeCopter() {
        Shell();
        Roof();
        const float middle = (room.left + room.right) * 0.5f;
        Dash({{{{room.dash - 0.012f, 0.95f}, {room.dash - 0.02f, 0.8f}, {room.dash - 0.04f, 0.7f}, {room.dash - 0.08f, 0.69f}, {room.dash - 0.16f, 0.76f}}, skin.dash}}, 0.0f, 0.0f);
        body.frame = {};
        body.Block({0.33f, -0.52f, 0.66f}, {0.17f, 0.2f, 0.09f}, 0.03f, skin.dash);
        Bezel({0.33f, -0.4f, 0.64f}, 0.034f);
        Switches(Place({0.33f, -0.475f, 0.562f}).Pitch(12.0f), 0.3f, 0.12f, 2, 6);
        body.Block({0.36f, -0.5f * fit.floor - 0.36f, 0.18f}, {0.09f, 0.5f * fit.floor - 0.34f, 0.32f}, 0.02f, skin.lower);
        Switches(Frame{{0.36f, -0.69f, 0.2f}, {1, 0, 0}, {0, 0.1f, 0.995f}, {0, -0.995f, 0.1f}}, 0.15f, 0.34f, 6, 3);
        Switches(Frame{{0.26f, room.roof - 0.035f, 0.12f}, {1, 0, 0}, {0, 0.1f, -0.995f}, {0, 0.995f, 0.1f}}, 0.22f, 0.26f, 4, 5);
        stick.frame = Place(stickAt);
        stick.Rod({0, -0.05f, -0.16f}, {0, 0.05f, 0.12f}, 0.013f, 0.012f, 10, kSteel);
        stick.Rod({0, 0.05f, 0.12f}, {0, 0.085f, 0.21f}, 0.021f, 0.021f, 12, kRubber);
        stick.Block({0, 0.094f, 0.23f}, {0.024f, 0.022f, 0.022f}, 0.016f, kPlastic);
        for (const float side : {-1.0f, 1.0f}) {
            const float x = side < 0.0f ? room.left - 0.32f : room.right + 0.32f;
            const float low = -fit.floor - 0.4f;
            body.frame = {};
            body.Tube(Curve({{x, low + 0.02f, -1.2f}, {x, low, -0.6f}, {x, low, 1.0f}, {x, low + 0.05f, 1.4f}, {x, low + 0.25f, 1.62f}}, 5), 0.03f, 10, kSteel);
            for (const float z : {-0.5f, 0.75f}) body.Tube(Curve({{middle, -fit.floor - 0.05f, z}, {x - side * 0.3f, -fit.floor - 0.07f, z}, {x, low, z}}, 5), 0.025f, 8, kSteel);
        }
        body.frame = {};
        body.Rod({middle, 0.28f, -1.1f}, {middle, 0.2f, -3.6f}, 0.2f, 0.07f, 16, skin.paint);
        body.Wall({middle, 0.2f, -3.2f}, {middle, 0.2f, -3.65f}, {middle, 0.75f, -3.85f}, {middle, 0.75f, -3.6f}, {-1.0f, 0.0f, 0.1f}, {accent, 0.5f, 14.0f});
        body.Block({middle, 0.52f, -0.5f}, {0.3f, 0.12f, 0.55f}, 0.1f, skin.paint);
        rotorAt = {middle, 1.02f, -0.35f};
        Spinner(4, 3.3f, 0.09f, true);
        const Colour tint{0.72f, 0.85f, 0.95f, 1.0f};
        Pane(12, 14, tint, 0.075f, [&](float up, float across) {
            const float side = across * 2.0f - 1.0f;
            const float turn = -0.5f + (kPi * 0.5f + 0.36f) * up;
            const float half = (room.right - room.left) * 0.5f;
            const float round = 1.0f - 0.22f * side * side;
            return Vec{middle + side * half, -0.36f + std::sin(turn) * 0.74f, 0.42f + std::max(std::cos(turn), 0.0f) * 0.86f * round};
        });
        for (const float x : {room.left + 0.02f, middle, room.right - 0.02f}) {
            const float side = (x - middle) / ((room.right - room.left) * 0.5f);
            Clay::Row bar;
            for (const float up : Steps(0.32f, 1.0f, 12)) {
                const float turn = -0.5f + (kPi * 0.5f + 0.36f) * up;
                bar.push_back({x, -0.36f + std::sin(turn) * 0.74f, 0.42f + std::max(std::cos(turn), 0.0f) * 0.86f * (1.0f - 0.22f * side * side)});
            }
            body.Tube(bar, 0.013f, 8, skin.pillar);
        }
        Seat(0.0f, false);
        Seat(room.mate, false);
        Belt(0.0f);
        Pedals();
        Guard();
    }

    Mesh FlightScreen(const CarShape::Dial& dial, int power, const Colour& accent, const Fit& fit) {
        Mesh mesh;
        Cabin::Paint(mesh, Cabin::ScreenPlace().Move({0, 0, -0.0008f}), fit, [&](Painter& paint) {
            const Colour back{0.03f, 0.035f, 0.045f, 1.0f};
            const Colour card{0.09f, 0.1f, 0.125f, 1.0f};
            const Colour bright = Canvas::Mix(accent, kWhite, 0.3f);
            paint.Box({-0.18f, -0.11f, 0.36f, 0.22f}, 0.006f, back);
            paint.depth = -0.0006f;
            Horizon(paint, {-0.172f, -0.074f, 0.196f, 0.176f}, dial.pitch, dial.bank);
            paint.depth = -0.0006f;
            paint.Box({0.032f, -0.102f, 0.14f, 0.204f}, 0.006f, card);
            paint.depth = -0.0012f;
            paint.Text({0.036f, 0.078f, 0.132f, 0.016f}, "SPEED", 0.012f, kGrey);
            paint.Text({0.036f, 0.032f, 0.132f, 0.048f}, std::to_string(dial.speed) + (dial.miles ? " mph" : " km/h"), 0.028f, kWhite);
            paint.Text({0.036f, 0.012f, 0.132f, 0.016f}, "HEIGHT", 0.012f, kGrey);
            paint.Text({0.036f, -0.034f, 0.132f, 0.048f}, std::to_string(dial.height) + (dial.miles ? " ft" : " m"), 0.028f, kWhite);
            paint.Text({0.036f, -0.054f, 0.132f, 0.016f}, "POWER", 0.012f, kGrey);
            for (int i = 0; i < 12; ++i) paint.Box({0.044f + 0.0098f * static_cast<float>(i), -0.088f, 0.0076f, 0.026f}, 0.0012f, i < power ? (i > 9 ? kAmber : bright) : Colour{0.17f, 0.18f, 0.21f, 1.0f});
            const int heading = (dial.heading % 360 + 360) % 360;
            paint.Text({-0.172f, -0.104f, 0.196f, 0.026f}, std::string(Compass(heading)) + "  " + std::to_string(heading) + "°", 0.02f, bright);
        });
        return mesh;
    }
}
