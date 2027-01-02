#include "CarParts.hpp"
#include "BodyKit.hpp"

namespace BloodedVR::CarParts {
    namespace {
        using namespace CarCabin;
        using CarBody::Lines;

        struct Shape {
            const char* id;
            float hue;
        };

        constexpr Shape kPlate{"item_metal_plate", 19.0f};
        constexpr Shape kPlank{"item_plank", 17.0f};
        constexpr Shape kBeam{"item_steel_beam", 242.0f};
        constexpr Shape kTube{"item_metal_rod", 171.0f};
        constexpr Shape kReel{"item_film_reel", 65.0f};
        constexpr Shape kBulb{"item_ticket_machine_bulb_yellow", 37.0f};
        constexpr Shape kBall{"item_metal_ball", 22.0f};
        constexpr Shape kCrate{"item_crate", 22.0f};
        constexpr int kStrong = 127;
        constexpr int kGreyed = -128;

        struct Paint_ {
            int hue = -1;
            int strength = 0;
        };

        const Paint_ kPlain{-1, 0};
        const Paint_ kPale{-1, kGreyed};
        const Paint_ kLit{37, kStrong};
        const Paint_ kBrake{0, kStrong};

        std::array<float, 4> Basis(const Vec& x, const Vec& y, const Vec& z) {
            const float trace = x.x + y.y + z.z;
            std::array<float, 4> q{};
            if (trace > 0.0f) {
                const float s = std::sqrt(trace + 1.0f) * 2.0f;
                q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
            } else if (x.x > y.y && x.x > z.z) {
                const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
                q = {0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
            } else if (y.y > z.z) {
                const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
                q = {(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
            } else {
                const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
                q = {(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
            }
            return q;
        }

        Paint_ Coloured(const Colour& colour) {
            const float high = std::max({colour[0], colour[1], colour[2]});
            const float low = std::min({colour[0], colour[1], colour[2]});
            const float range = high - low;
            if (high < 0.02f || range / high < 0.18f) return kPale;
            float hue = 0.0f;
            if (high == colour[0]) hue = (colour[1] - colour[2]) / range;
            else if (high == colour[1]) hue = 2.0f + (colour[2] - colour[0]) / range;
            else hue = 4.0f + (colour[0] - colour[1]) / range;
            return {static_cast<int>(std::lround((hue < 0.0f ? hue + 6.0f : hue) / 6.0f * 256.0f)) % 256, kStrong};
        }

        struct Yard {
            Plan plan;
            Fit fit;

            void Put(const Shape& shape, const Vec& at, const Vec& long_, const Vec& out, float scale, const Paint_& paint, bool rotor = false) {
                const Vec y = Unit(long_);
                const Vec z = Unit(out - y * Dot(out, y));
                const Vec x = Cross(y, z);
                const Vec place = Cabin::Bend(at, fit);
                const int hue = paint.hue < 0 ? 0 : ((paint.hue - static_cast<int>(std::lround(shape.hue))) % 256 + 256) % 256;
                plan.pieces.push_back({shape.id, {place.x, place.y, place.z}, Basis(x, y, z), std::clamp(scale, 0.2f, 2.5f), hue, paint.strength, rotor});
            }

            void Bar(const Shape& shape, const Vec& from, const Vec& to, const Vec& out, float length, const Paint_& paint) {
                const Vec way = to - from;
                Put(shape, Between(from, to, 0.5f), way, out, std::sqrt(Dot(way, way)) / length, paint);
            }

            void Tyre(const Vec& at, float radius) { Put(kReel, at, {1, 0, 0}, {0, 0, 1}, radius / 0.375f, kPale); }
            void Lamp(const Vec& at, const Vec& way, float size, const Paint_& paint) { Put(kBulb, at - Unit(way) * (0.1f * size), way, std::fabs(way.y) > 0.9f ? Vec{0, 0, 1} : Vec{0, 1, 0}, size, paint); }
        };
    }

    std::array<float, 3> Turned(const std::array<float, 4>& q, const std::array<float, 3>& v) {
        const Vec u{q[0], q[1], q[2]};
        const Vec way{v[0], v[1], v[2]};
        const Vec t = Cross(u, way) * 2.0f;
        const Vec made = way + t * q[3] + Cross(u, t);
        return {made.x, made.y, made.z};
    }

    std::array<float, 4> Joined(const std::array<float, 4>& a, const std::array<float, 4>& b) {
        return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] + a[1] * b[3] + a[2] * b[0] - a[0] * b[2],
                a[3] * b[2] + a[2] * b[3] + a[0] * b[1] - a[1] * b[0], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    }

    Piece Placed(const Plan& plan, std::size_t index, float degrees) {
        Piece piece = plan.pieces[index];
        if (!piece.rotor) return piece;
        const float half = degrees / 360.0f * kPi;
        const std::array<float, 4> spin = plan.upright ? std::array<float, 4>{0.0f, std::sin(half), 0.0f, std::cos(half)} : std::array<float, 4>{0.0f, 0.0f, std::sin(half), std::cos(half)};
        const std::array<float, 3> off = Turned(spin, {piece.at[0] - plan.hub[0], piece.at[1] - plan.hub[1], piece.at[2] - plan.hub[2]});
        for (std::size_t i = 0; i < 3; ++i) piece.at[i] = plan.hub[i] + off[i];
        piece.turn = Joined(spin, piece.turn);
        return piece;
    }

    Plan Make(int kind, const Colour& accent, const Fit& fit) {
        const Cabin cabin(kind, accent, fit);
        const Room& room = cabin.Space();
        Lines lines = CarBody::LinesOf(kind);
        const Paint_ paint = Coloured(cabin.Looks().paint.base);
        const Paint_ trim = Coloured(accent);
        const float ground = -fit.floor - CarBody::Under(kind);
        const float middle = (room.left + room.right) * 0.5f;
        const float half = (room.right - room.left) * 0.5f + 0.1f;
        const float radius = lines.radius * std::clamp(-ground, 0.82f, 1.15f);
        Yard yard;
        yard.fit = fit;
        yard.Lamp(kind == Bike || kind == Chopper ? Vec{0.0f, -0.95f, 0.18f} : kind >= Plane ? Vec{middle, -0.52f, 1.1f} : Vec{middle, room.dash - 0.12f, room.cowl}, {0, 0, 1}, 0.2f, kPale);
        if (kind == Bike || kind == Chopper) {
            const float axle = ground + 0.3f;
            const float front = kind == Bike ? 1.2f : 1.54f;
            const float back = kind == Bike ? -0.58f : -0.66f;
            const Paint_ tank = kind == Bike ? trim : Paint_{12, kStrong};
            yard.Put(kCrate, {0.0f, -0.95f, 0.18f}, {0, 1, 0}, {0, 0, 1}, 0.5f, kPale);
            yard.Tyre({0.0f, axle, front}, 0.3f);
            yard.Tyre({0.0f, axle, back}, 0.3f);
            yard.Put(kBall, {0.0f, -0.7f, 0.34f}, {0, 1, 0}, {0, 0, 1}, 0.42f, tank);
            yard.Put(kPlank, {0.0f, -0.74f, -0.3f}, {0, -0.02f, -1}, {0, 1, 0}, 0.52f, tank);
            for (const float side : {-0.1f, 0.1f}) yard.Bar(kTube, {side, -0.42f, 0.62f}, {side, axle, front}, {1, 0, 0}, 1.35f, kPale);
            yard.Bar(kTube, {-0.36f, -0.4f, 0.57f}, {0.36f, -0.4f, 0.57f}, {0, 0, 1}, 1.35f, kPlain);
            yard.Bar(kTube, {0.13f, -1.04f, 0.3f}, {0.13f, -1.0f, back - 0.12f}, {1, 0, 0}, 1.35f, kPale);
            yard.Lamp({0.0f, -0.45f, kind == Bike ? 1.0f : 0.9f}, {0, 0, 1}, 0.6f, kLit);
            yard.Lamp({0.0f, -0.68f, -0.72f}, {0, 0, -1}, 0.3f, kBrake);
            return yard.plan;
        }
        if (kind == Plane) {
            const float low = -fit.floor;
            yard.Put(kPlate, {middle, low, 0.1f}, {0, 0, 1}, {0, 1, 0}, 0.95f, paint);
            for (const float side : {-1.0f, 1.0f}) {
                yard.Put(kPlank, {middle + side * 0.6f, -0.58f, 0.02f}, {0, 0, 1}, {side, 0, 0}, 1.55f, paint);
                yard.Bar(kPlank, {middle + side * 0.52f, -0.46f, -1.1f}, {middle + side * 0.08f, -0.34f, -3.9f}, {side, 0, 0.1f}, 1.55f, paint);
                yard.Put(kPlank, {side * 1.9f, 0.37f, -0.06f}, {side, 0.03f, 0}, {0, 1, 0}, 2.2f, trim);
                yard.Put(kPlank, {middle + side * 0.62f, -0.2f, -3.75f}, {side, 0, 0}, {0, 1, 0}, 0.75f, paint);
                yard.Tyre({middle + side * 0.95f, ground + 0.2f, 0.72f}, 0.2f);
                yard.Bar(kTube, {side * 1.75f, 0.33f, 0.0f}, {middle + side * 0.56f, -0.66f, 0.15f}, {0, 0, 1}, 1.35f, kPale);
            }
            yard.Put(kCrate, {middle, -0.48f, 1.3f}, {0, 1, 0}, {0, 0, 1}, 0.75f, paint);
            yard.Put(kPlank, {middle, 0.28f, -3.85f}, {0, 1, -0.15f}, {1, 0, 0}, 0.62f, trim);
            yard.Put(kPlank, {middle, -0.47f, 1.72f}, {0, 1, 0}, {0, 0.25f, 1}, 1.0f, kPale, true);
            yard.plan.hub = {middle, -0.47f, 1.72f};
            return yard.plan;
        }
        if (kind == Jet) {
            const float low = -fit.floor - 0.04f;
            yard.Put(kPlate, {middle, low, 0.0f}, {0, 0, 1}, {0, 1, 0}, 1.1f, paint);
            yard.Put(kPlate, {middle, low + 0.06f, -1.9f}, {0, 0, 1}, {0, 1, 0}, 1.5f, paint);
            for (const float side : {-1.0f, 1.0f}) {
                yard.Put(kPlank, {middle + side * 0.63f, -0.55f, 0.05f}, {0, 0, 1}, {side, 0, 0}, 1.4f, paint);
                yard.Bar(kPlank, {middle + side * 0.5f, -0.5f, 1.05f}, {middle + side * 0.04f, -0.58f, 3.25f}, {side, 0, 0.2f}, 1.55f, paint);
                yard.Put(kPlate, {middle + side * 0.36f, -0.26f, -2.0f}, {0, 0, 1}, {side * 0.7f, 1, 0}, 1.2f, paint);
                yard.Bar(kPlank, {middle + side * 0.6f, -0.56f, -0.5f}, {middle + side * 3.0f, -0.54f, -1.9f}, {0, 1, 0}, 1.55f, paint);
                yard.Bar(kPlank, {middle + side * 0.6f, -0.57f, -1.4f}, {middle + side * 2.7f, -0.55f, -2.2f}, {0, 1, 0}, 1.55f, paint);
                yard.Bar(kPlank, {middle + side * 0.6f, -0.42f, -2.5f}, {middle + side * 0.86f, 0.72f, -3.2f}, {side, 0.1f, 0}, 1.55f, trim);
                yard.Put(kPlank, {middle + side * 1.2f, -0.5f, -3.4f}, {side, 0, -0.25f}, {0, 1, 0}, 0.8f, paint);
                yard.Put(kReel, {middle + side * 0.27f, -0.56f, -3.4f}, {0, 0, 1}, {0, 1, 0}, 0.66f, {20, kStrong});
                yard.Tyre({middle + side * 0.62f, ground + 0.17f, -1.0f}, 0.17f);
            }
            yard.Tyre({middle, ground + 0.17f, 1.9f}, 0.17f);
            return yard.plan;
        }
        if (kind == Copter) {
            const float low = -fit.floor - 0.02f;
            yard.Put(kPlate, {middle, low, 0.05f}, {0, 0, 1}, {0, 1, 0}, 1.3f, paint);
            yard.Put(kPlate, {middle, room.roof + 0.04f, -0.1f}, {0, 0, 1}, {0, 1, 0}, 1.05f, paint);
            for (const float side : {-1.0f, 1.0f}) {
                yard.Put(kPlank, {middle + side * 0.94f, low + 0.25f, 0.1f}, {0, 0, 1}, {side, 0, 0}, 1.35f, paint);
                yard.Bar(kTube, {middle + side * 1.2f, ground + 0.03f, -1.2f}, {middle + side * 1.2f, ground + 0.03f, 1.5f}, {1, 0, 0}, 1.35f, kPale);
                yard.Bar(kTube, {middle + side * 0.8f, room.roof, -0.6f}, {middle + side * 0.9f, -0.45f, -0.7f}, {1, 0, 0}, 1.35f, kPale);
                yard.Bar(kTube, {middle + side * 0.7f, room.roof, 0.5f}, {middle + side * 0.8f, -0.42f, 1.1f}, {1, 0, 0}, 1.35f, kPale);
            }
            yard.Put(kPlank, {middle, low + 0.25f, 1.16f}, {1, 0, 0}, {0, 0.2f, 1}, 1.15f, paint);
            yard.Put(kPlate, {middle, -0.25f, -0.86f}, {0, 1, 0}, {0, 0, 1}, 0.95f, paint);
            yard.Bar(kBeam, {middle, 0.28f, -0.9f}, {middle, 0.3f, -3.6f}, {1, 0, 0}, 1.56f, paint);
            yard.Put(kPlank, {middle, 0.6f, -3.6f}, {0, 1, -0.25f}, {1, 0, 0}, 0.6f, trim);
            yard.Bar(kTube, {middle, 0.36f, -0.35f}, {middle, 1.02f, -0.35f}, {1, 0, 0}, 1.35f, kPale);
            for (const float side : {-1.0f, 1.0f}) yard.Put(kPlank, {middle + side * 1.55f, 1.04f, -0.35f}, {side, 0, 0}, {0, 1, 0}, 2.0f, kPale, true);
            yard.plan.hub = {middle, 1.04f, -0.35f};
            yard.plan.upright = true;
            return yard.plan;
        }
        const float belt = room.belt;
        const float sill = ground + 0.16f;
        const float high = belt - sill;
        const float length = lines.nose - lines.tail;
        const float along = length * 0.5f;
        const float cowl = room.dash - 0.01f;
        const float nose = cowl - lines.hood;
        const float panel = std::max(high / 0.31f * 0.94f, along / 1.55f);
        yard.Put(kPlate, {middle, ground + 0.12f, 0.1f}, {0, 0, 1}, {0, 1, 0}, half * 2.0f / 1.38f * 0.96f, kPale);
        for (const float side : {-1.0f, 1.0f}) {
            const float x = middle + side * half;
            yard.Put(kPlank, {x, (belt + sill) * 0.5f, lines.nose - along * 0.5f}, {0, -lines.hood * 0.4f / along, 1}, {side, 0, 0}, panel, paint);
            yard.Put(kPlank, {x, (belt + sill) * 0.5f, lines.tail + along * 0.5f}, {0, 0, 1}, {side, 0, 0}, panel, paint);
            for (const float axle : {lines.front, lines.rear}) yard.Tyre({x + side * 0.03f, ground + radius, axle}, radius);
            yard.Bar(kTube, {x - side * 0.09f, room.dash, room.cowl - 0.02f}, {x - side * 0.16f, room.roof, room.header}, {1, 0, 0}, 1.35f, paint);
            yard.Bar(kTube, {x - side * 0.16f, room.roof, -0.5f}, {x - side * 0.1f, belt, room.back - 0.42f}, {1, 0, 0}, 1.35f, paint);
            yard.Lamp({middle + side * half * 0.74f, nose - 0.13f, lines.nose + 0.02f}, {0, 0, 1}, 0.6f, kLit);
            yard.Lamp({middle + side * half * 0.78f, belt - 0.1f, lines.tail - 0.02f}, {0, 0, -1}, 0.45f, kBrake);
        }
        const float across = half * 2.0f / 1.55f;
        yard.Put(kPlank, {middle, (nose + ground + 0.2f) * 0.5f, lines.nose - 0.02f}, {1, 0, 0}, {0, 0, 1}, across, paint);
        yard.Put(kPlank, {middle, (belt + ground + 0.24f) * 0.5f, lines.tail + 0.02f}, {1, 0, 0}, {0, 0, -1}, across, paint);
        const float hood = std::min(lines.nose - room.cowl, half * 2.0f) / 1.38f;
        const Vec slope{0, -lines.hood, lines.nose - room.cowl};
        yard.Put(kPlate, {middle - (half * 2.0f - hood * 1.38f) * 0.5f, (cowl + nose) * 0.5f, (room.cowl + lines.nose) * 0.5f}, slope, {0, 1, 0}, hood, paint);
        yard.Put(kPlate, {middle + (half * 2.0f - hood * 1.38f) * 0.5f, (cowl + nose) * 0.5f + 0.004f, (room.cowl + lines.nose) * 0.5f}, slope, {0, 1, 0}, hood, paint);
        yard.Put(kPlate, {middle, room.roof + 0.05f, (room.header - 0.62f) * 0.5f}, {0, 0, 1}, {0, 1, 0}, (half * 2.0f - 0.3f) / 1.38f, kind == Super || kind == Electric ? kPale : paint);
        const float deck = room.back - 0.42f;
        if (lines.bed) {
            yard.Put(kPlate, {middle, belt - 0.38f, (deck + lines.tail) * 0.5f}, {0, 0, 1}, {0, 1, 0}, half * 2.0f / 1.38f * 0.94f, kPale);
            return yard.plan;
        }
        for (const float share : {0.27f, 0.75f}) yard.Put(kPlank, {middle, belt + 0.01f, deck + (lines.tail - deck) * share}, {1, 0, 0}, {0, 1, 0}, across * 0.98f, paint);
        if (lines.wing >= 2) {
            const bool roof = lines.wing == 4;
            yard.Put(kPlank, {middle, roof ? room.roof + 0.14f : belt + (lines.wing == 3 ? 0.36f : 0.24f), roof ? -0.72f : lines.tail + 0.06f}, {1, 0, 0}, {0, 1, -0.15f}, across * 0.9f, kind == Race ? trim : kind == Super ? kPale : paint);
        }
        return yard.plan;
    }
}
