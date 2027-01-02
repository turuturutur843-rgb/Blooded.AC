#include "BodyKit.hpp"

namespace BloodedVR::CarBody {
    namespace {
        const Finish kDark{{0.1f, 0.1f, 0.11f, 1.0f}, 0.4f, 12.0f};
        const Finish kTyre{{0.06f, 0.06f, 0.066f, 1.0f}, 0.1f, 10.0f};
        const Finish kTailLight{{0.95f, 0.08f, 0.06f, 1.0f}, 0.5f, 12.0f};
        const Finish kHeadlight{{1.0f, 0.97f, 0.88f, 1.0f}, 0.6f, 12.0f};

        float Power(float value, float by) { return std::copysign(std::pow(std::fabs(value), by), value); }
    }

    void Coach::Cycle() {
        const bool sporty = kind == Bike;
        const float axle = ground + (sporty ? 0.29f : 0.32f);
        const float back = sporty ? -0.58f : -0.66f;
        const Finish paint = sporty ? Finish{Canvas::Mix({0.1f, 0.1f, 0.11f, 1.0f}, accent, 0.72f), 0.8f, 18.0f} : Finish{{0.045f, 0.045f, 0.052f, 1.0f}, 0.9f, 16.0f};
        body.heart = {0.0f, -0.86f, 0.2f};
        body.frame = {};
        Wheel(sporty ? 0.29f : 0.32f, sporty ? 0.13f : 0.12f, sporty ? kDark : kChrome, sporty ? 5 : 14);
        hubs.push_back({{0.0f, axle, sporty ? 1.2f : 1.54f}, sporty ? 0.29f : 0.32f, true, false});
        hubs.push_back({{0.0f, axle, back}, sporty ? 0.29f : 0.32f, false, false});
        const auto fender = [&](float z, float from, float to, float radius, float half) {
            std::vector<Clay::Row> rows;
            for (const float turn : Steps(from, to, 14)) {
                Clay::Row row;
                for (const float x : Steps(-1.0f, 1.0f, 8)) {
                    const float far = radius + 0.02f * (1.0f - x * x * x * x);
                    row.push_back({x * half, axle + std::sin(turn * kPi) * far, z + std::cos(turn * kPi) * far});
                }
                rows.push_back(row);
            }
            body.heart = {0.0f, axle, z};
            body.Loft(rows, paint);
            body.heart = {0.0f, -0.86f, 0.2f};
        };
        if (sporty) {
            fender(1.2f, 0.2f, 0.85f, 0.305f, 0.075f);
            body.Block({0.0f, -0.93f, 0.2f}, {0.13f, 0.13f, 0.2f}, 0.03f, kDark);
            body.Block({0.0f, -0.82f, 0.36f}, {0.12f, 0.06f, 0.1f}, 0.02f, kSteel);
            for (const float side : {-1.0f, 1.0f}) {
                body.frame = {{side * 0.13f, -0.96f, 0.1f}, {0, 0, 1}, {0, 1, 0}, {-side, 0, 0}};
                body.Spin({}, {{0.001f, -0.035f}, {0.07f, -0.035f}, {0.085f, -0.02f}, {0.09f, 0.02f}}, 22, kSteel);
                body.frame = {};
                body.Rod({side * 0.09f, -0.95f, 0.0f}, {side * 0.09f, axle, back}, 0.034f, 0.026f, 10, kSteel);
                body.Rod({side * 0.1f, axle, back}, {side * 0.125f, axle, back}, 0.03f, 0.022f, 10, kChrome);
                body.Rod({side * 0.12f, -1.06f, -0.05f}, {side * 0.24f, -1.05f, -0.06f}, 0.013f, 0.013f, 8, kRubber);
                std::vector<Clay::Row> panel;
                for (const float down : Steps(0.0f, 1.0f, 8)) {
                    Clay::Row row;
                    for (const float along : Steps(0.0f, 1.0f, 8)) {
                        const float front = 0.9f - 0.22f * down;
                        const float rear = 0.42f - 0.34f * down * down;
                        row.push_back({side * (0.235f - 0.02f * along - 0.1f * down * down - 0.03f * along * (1.0f - down)), -0.57f - 0.58f * down - 0.05f * along * (1.0f - down), front + (rear - front) * along});
                    }
                    panel.push_back(row);
                }
                body.Loft(panel, paint);
                Clay::Row edge;
                for (const float down : Steps(0.1f, 0.95f, 8)) edge.push_back({side * (0.222f - 0.1f * down * down), -0.585f - 0.58f * down, 0.56f - 0.1f * down});
                body.Tube(edge, 0.008f, 6, {Canvas::Mix(accent, kWhite, 0.6f), 0.4f, 12.0f});
                body.Block({side * 0.085f, -0.535f, 1.115f}, {0.055f, 0.022f, 0.02f}, 0.014f, kHeadlight);
            }
            body.Tube(Curve({{0.05f, -0.86f, 0.46f}, {0.08f, -1.08f, 0.42f}, {0.1f, -1.12f, 0.1f}, {0.15f, -1.04f, -0.2f}, {0.18f, -0.93f, -0.38f}}, 6), 0.026f, 12, kSteel);
            body.Rod({0.18f, -0.94f, -0.36f}, {0.2f, -0.84f, -0.78f}, 0.046f, 0.052f, 16, kDark);
            body.Rod({0.2f, -0.84f, -0.78f}, {0.2f, -0.838f, -0.79f}, 0.036f, 0.034f, 14, kHole);
            body.Block({0.0f, -0.7f, -0.56f}, {0.075f, 0.03f, 0.13f}, 0.024f, paint);
            body.Block({0.0f, -0.69f, -0.685f}, {0.05f, 0.014f, 0.012f}, 0.008f, kTailLight);
            body.Block({0.0f, -0.82f, -0.7f}, {0.06f, 0.07f, 0.008f}, 0.005f, kPlastic);
            body.Rod({0.0f, -0.72f, -0.3f}, {0.0f, -0.95f, -0.28f}, 0.03f, 0.03f, 10, {{0.85f, 0.65f, 0.1f, 1.0f}, 0.5f, 12.0f});
            return;
        }
        fender(back, 0.05f, 0.78f, 0.345f, 0.085f);
        fender(1.54f, 0.35f, 0.85f, 0.345f, 0.07f);
        body.Block({0.0f, -1.08f, 0.21f}, {0.11f, 0.075f, 0.17f}, 0.04f, kSteel);
        body.Block({0.0f, -1.07f, -0.1f}, {0.1f, 0.06f, 0.1f}, 0.03f, kDark);
        for (const float side : {-1.0f, 1.0f}) {
            body.frame = {{side * 0.12f, -1.07f, 0.2f}, {0, 0, 1}, {0, 1, 0}, {-side, 0, 0}};
            body.Spin({}, {{0.001f, -0.03f}, {0.06f, -0.03f}, {0.075f, -0.01f}, {0.08f, 0.02f}}, 22, kChrome);
            body.frame = {};
            body.Tube(Curve({{side * 0.03f, -0.52f, 0.6f}, {side * 0.06f, -0.8f, 0.56f}, {side * 0.1f, -1.12f, 0.44f}, {side * 0.11f, -1.17f, 0.1f}, {side * 0.11f, -1.12f, -0.24f}, {side * 0.11f, axle, back}}, 6), 0.02f, 10, paint);
            body.Tube({{side * 0.11f, axle, back}, {side * 0.07f, -0.8f, -0.14f}, {side * 0.03f, -0.68f, 0.1f}}, 0.018f, 10, paint);
            body.Rod({side * 0.1f, axle, back}, {side * 0.13f, axle, back}, 0.03f, 0.022f, 10, kChrome);
            body.Rod({side * 0.11f, -1.14f, 0.42f}, {side * 0.27f, -1.13f, 0.44f}, 0.015f, 0.015f, 8, kRubber);
            body.Rod({side * 0.06f, -0.75f, -0.4f}, {side * 0.11f, axle, back}, 0.008f, 0.008f, 6, kChrome);
        }
        body.frame = Frame{{0.0f, -0.42f, 0.87f}, {1, 0, 0}, {0, 1, 0}, {0, 0, -1}};
        body.Spin({}, {{0.092f, -0.042f}, {0.06f, -0.052f}, {0.001f, -0.058f}}, 22, kHeadlight);
        body.frame = {};
        body.Block({0.0f, axle + 0.27f, back - 0.24f}, {0.04f, 0.022f, 0.02f}, 0.014f, kTailLight);
    }

    void Coach::Leg(float length, float radius) {
        tyre.change = {};
        tyre.frame = {{0, 0, 0}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}};
        tyre.Torus({}, radius * 0.66f, radius * 0.34f, 0.0f, 2.0f * kPi, 24, 10, kTyre);
        tyre.Spin({}, {{0.001f, -radius * 0.2f}, {radius * 0.4f, -radius * 0.18f}, {radius * 0.46f, 0.0f}, {radius * 0.4f, radius * 0.18f}, {0.001f, radius * 0.2f}}, 16, kSteel);
        tyre.frame = {};
        tyre.Rod({0.0f, 0.0f, 0.0f}, {0.0f, length * 0.55f, 0.02f}, 0.022f, 0.022f, 10, kChrome);
        tyre.Rod({0.0f, length * 0.5f, 0.02f}, {0.0f, length, 0.04f}, 0.036f, 0.036f, 10, {{0.75f, 0.76f, 0.78f, 1.0f}, 0.3f, 12.0f});
        tyre.Rod({0.0f, length * 0.45f, 0.02f}, {0.0f, length, 0.26f}, 0.014f, 0.014f, 8, kSteel);
    }

    void Coach::Hull(const std::vector<Ring>& rings, const Finish& finish, bool lid) {
        std::vector<Clay::Row> rows;
        for (std::size_t i = 0; i < rings.size(); ++i) {
            const Ring& ring = rings[i];
            Clay::Row row;
            for (const float turn : Steps(0.0f, lid ? 2.0f : 1.0f, lid ? 48 : 28)) {
                const float a = turn * kPi;
                const float middle_ = lid ? (ring.top + ring.bottom) * 0.5f : ring.top;
                const float high = lid ? (ring.top - ring.bottom) * 0.5f : ring.top - ring.bottom;
                row.push_back({middle + Power(std::cos(a), 2.0f / ring.square) * ring.half, middle_ - Power(std::sin(a), 2.0f / ring.square) * high, ring.z});
            }
            rows.push_back(row);
        }
        body.frame = {};
        float top = 0.0f;
        for (const Ring& ring : rings) top += (ring.top + ring.bottom) * 0.5f / static_cast<float>(rings.size());
        body.heart = {middle, top, (rings.front().z + rings.back().z) * 0.5f};
        body.Loft(rows, finish);
    }

    void Coach::Fin(const Vec& front, const Vec& back, const Vec& high, const Vec& low, float thick, const Finish& finish) {
        const Vec out = Unit(Cross(back - front, high - front)) * (thick * 0.5f);
        body.frame = {};
        for (const float way : {-1.0f, 1.0f}) body.Wall(front + out * way, back + out * way, high + out * (way * 0.6f), low + out * (way * 0.6f), out * way, finish);
        body.Tube({front, low, high, back}, thick * 0.5f, 8, finish);
    }

    void Coach::Airplane() {
        const float belt = room.belt;
        const float low = -fit.floor - 0.085f;
        const float half = (room.right - room.left) * 0.5f + 0.07f;
        Hull({{1.07f, half - 0.03f, belt - 0.02f, low + 0.14f, 3.6f}, {0.9f, half, belt, low + 0.02f, 7.0f}, {0.4f, half, belt, low, 8.0f}, {-0.3f, half, belt, low, 8.0f}, {-1.0f, half, belt + 0.01f, low + 0.01f, 7.0f}, {-1.2f, half - 0.02f, belt + 0.02f, low + 0.06f, 3.6f}}, skin.paint, false);
        Hull({{-1.1f, half - 0.02f, belt + 0.12f, low + 0.05f, 3.4f}, {-1.4f, half - 0.08f, belt + 0.12f, low + 0.12f, 3.0f}, {-2.1f, half * 0.66f, belt + 0.1f, low + 0.26f, 2.6f}, {-3.0f, half * 0.4f, belt + 0.07f, low + 0.4f, 2.3f}, {-3.9f, half * 0.14f, belt + 0.05f, low + 0.52f, 2.0f}, {-4.05f, 0.01f, belt + 0.03f, belt - 0.04f, 2.0f}}, skin.paint, true);
        body.heart = {middle, -0.5f, 0.0f};
        for (const float side : {-1.0f, 1.0f}) {
            const float edge = middle + side * (half + 0.004f);
            body.Wall({edge, belt - 0.13f, 0.98f}, {edge, belt - 0.13f, -1.05f}, {edge, belt - 0.2f, -1.05f}, {edge, belt - 0.2f, 0.98f}, {side, 0.1f, 0}, {accent, 0.5f, 12.0f});
            Mark(Frame{{edge + side * 0.004f, belt - 0.36f, -0.5f}, {0, 0, side < 0.0f ? -1.0f : 1.0f}, {0, 1, 0}, {-side, 0, 0}}, [&](Painter& paint) { paint.Text({-0.5f, -0.1f, 1.0f, 0.2f}, "BLOODED.AC", 0.17f, kInk); });
            const float root = middle + side * 0.06f;
            Fin({root, belt + 0.0f, -3.2f}, {root, belt + 0.0f, -3.95f}, {middle + side * 1.15f, belt + 0.03f, -3.95f}, {middle + side * 1.15f, belt + 0.03f, -3.55f}, 0.035f, skin.paint);
        }
        Fin({middle, belt + 0.06f, -3.05f}, {middle, belt + 0.04f, -4.05f}, {middle, belt + 0.95f, -4.15f}, {middle, belt + 0.95f, -3.72f}, 0.04f, {accent, 0.6f, 16.0f});
        const float axle = ground + 0.08f;
        body.Rod({middle, low + 0.52f, -3.7f}, {middle, axle, -3.86f}, 0.016f, 0.014f, 8, kSteel);
        body.frame = {{middle, axle, -3.86f}, {0, 0, 1}, {0, 1, 0}, {-1, 0, 0}};
        body.Torus({}, 0.05f, 0.03f, 0.0f, 2.0f * kPi, 20, 8, kTyre);
        body.frame = {};
        for (const float side : {room.left + 0.06f, room.right - 0.06f}) body.Tube({{side, belt, -1.12f}, {side, room.roof + 0.02f, -0.5f}}, 0.024f, 10, skin.paint);
        Pane(10, 5, {0.1f, 0.14f, 0.18f, 0.5f}, [&](float along, float down) {
            const float share = along * 2.0f - 1.0f;
            return Vec{middle + share * (half - 0.11f), room.roof + (belt + 0.06f - room.roof) * down, -0.5f - 0.64f * down};
        });
    }

    void Coach::Fighter() {
        const float belt = room.belt;
        const float low = -fit.floor - 0.085f;
        const float half = (room.right - room.left) * 0.5f;
        const Finish under{{0.58f, 0.61f, 0.65f, 1.0f}, 0.2f, 12.0f};
        Hull({{1.06f, half * 1.02f, belt - 0.02f, low + 0.1f, 2.8f}, {0.8f, half + 0.06f, belt, low, 7.0f}, {0.3f, half + 0.08f, belt, low, 8.0f}, {-0.3f, half + 0.09f, belt, low, 8.0f}, {-0.74f, half + 0.1f, belt, low, 7.0f}}, skin.paint, false);
        Hull({{-0.72f, half + 0.1f, -0.45f, low, 7.0f}, {-1.2f, half + 0.12f, -0.45f, low, 5.0f}, {-2.2f, half + 0.11f, -0.45f, low + 0.05f, 3.0f}, {-3.0f, half + 0.08f, -0.45f, low + 0.14f, 2.8f}, {-3.34f, half + 0.02f, -0.45f, low + 0.2f, 2.6f}}, under, false);
        for (const float side : {-1.0f, 1.0f}) {
            const float x = middle + side * 0.27f;
            body.frame = Place({x, -0.56f, -3.3f});
            body.heart = {x, -0.56f, -3.4f};
            body.Spin({}, {{0.25f, 0.06f}, {0.26f, -0.1f}, {0.22f, -0.34f}, {0.2f, -0.36f}, {0.17f, -0.2f}, {0.16f, 0.0f}}, 26, kSteel);
            body.Spin({}, {{0.18f, -0.06f}, {0.001f, -0.04f}}, 22, {{0.95f, 0.42f, 0.1f, 1.0f}, 0.4f, 12.0f});
            body.frame = {};
            body.heart = {middle, -0.5f, -1.0f};
            Fin({middle + side * 0.6f, -0.5f, -2.6f}, {middle + side * 0.6f, -0.5f, -3.5f}, {middle + side * 1.75f, -0.5f, -3.75f}, {middle + side * 1.75f, -0.5f, -3.4f}, 0.04f, skin.paint);
            body.Block({middle + side * 1.6f, -0.72f, -1.0f}, {0.02f, 0.1f, 0.22f}, 0.012f, skin.paint);
            body.Rod({middle + side * 1.6f, -0.84f, -1.75f}, {middle + side * 1.6f, -0.84f, 0.05f}, 0.06f, 0.06f, 14, {kWhite, 0.4f, 12.0f});
            body.Rod({middle + side * 1.6f, -0.84f, 0.05f}, {middle + side * 1.6f, -0.84f, 0.35f}, 0.06f, 0.006f, 14, {accent, 0.5f, 12.0f});
            body.Wall({middle + side * 1.5f, -0.84f, -1.75f}, {middle + side * 1.78f, -0.84f, -1.75f}, {middle + side * 1.7f, -0.84f, -1.5f}, {middle + side * 1.5f, -0.84f, -1.5f}, {0, 1, 0}, kDark);
        }
        const float length = -0.62f - ground - 0.16f;
        Leg(length, 0.16f);
        legs = true;
        for (const Vec& foot : {Vec{middle, 0, 1.9f}, Vec{middle - 0.62f, 0, -1.0f}, Vec{middle + 0.62f, 0, -1.0f}}) hubs.push_back({{foot.x, ground + 0.16f, foot.z}, 0.16f, false, false});
        Pane(22, 10, {0.3f, 0.24f, 0.1f, 0.42f}, [&](float across, float down) {
            const float along = 1.0f - down;
            const float turn = kPi * across;
            const float high = (0.52f - 0.16f * std::pow(std::fabs(along - 0.42f) * 1.7f, 2.0f)) * (1.0f - 0.72f * Soft(0.62f, 1.0f, along));
            return Vec{middle - std::cos(turn) * half * (1.0f - 0.12f * Soft(0.7f, 1.0f, along)) * 1.01f, belt + 0.01f + std::sin(turn) * high * 1.02f, -0.7f + 1.72f * along};
        });
    }

    void Coach::Chopped() {
        const float belt = room.belt;
        const float low = -fit.floor - 0.09f;
        const float half = (room.right - room.left) * 0.5f + 0.08f;
        Hull({{1.5f, half * 0.34f, belt - 0.04f, belt - 0.14f, 2.0f}, {1.44f, half * 0.6f, belt - 0.02f, low + 0.2f, 2.3f}, {1.3f, half * 0.82f, belt, low + 0.08f, 2.7f}, {1.05f, half * 0.98f, belt, low + 0.01f, 5.0f}, {0.6f, half, belt, low, 8.0f}, {-0.3f, half, belt, low, 8.0f}, {-0.8f, half * 0.99f, belt, low, 7.0f}}, skin.paint, false);
        Hull({{-0.76f, half * 0.99f, 0.3f, low, 7.0f}, {-1.05f, half * 0.93f, 0.37f, low + 0.05f, 4.4f}, {-1.3f, half * 0.68f, 0.4f, low + 0.36f, 2.5f}, {-1.65f, half * 0.38f, 0.42f, -0.1f, 2.2f}, {-2.0f, 0.18f, 0.43f, 0.08f, 2.0f}}, skin.paint, true);
        body.Wall({room.left - 0.06f, low + 0.1f, -0.79f}, {room.right + 0.06f, low + 0.1f, -0.79f}, {room.right + 0.02f, room.roof - 0.02f, -0.79f}, {room.left - 0.02f, room.roof - 0.02f, -0.79f}, {0, 0.2f, 1}, skin.lower);
        body.heart = {middle, 0.2f, -2.5f};
        const Finish end{accent, 0.5f, 14.0f};
        for (const float side : {-1.0f, 1.0f}) {
            Fin({middle + side * 0.08f, 0.24f, -2.9f}, {middle + side * 0.08f, 0.24f, -3.2f}, {middle + side * 0.62f, 0.24f, -3.24f}, {middle + side * 0.62f, 0.24f, -3.0f}, 0.03f, skin.paint);
            const float edge = middle + side * (half * 1.0f + 0.004f);
            body.Wall({edge, belt - 0.12f, 0.9f}, {edge, belt - 0.12f, -0.7f}, {edge, belt - 0.2f, -0.7f}, {edge, belt - 0.2f, 0.9f}, {side, 0.1f, 0}, {kWhite, 0.4f, 12.0f});
        }
        body.frame = {{middle - 0.12f, 0.5f, -3.72f}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}};
        body.Spin({}, {{0.001f, -0.05f}, {0.04f, -0.04f}, {0.045f, 0.1f}}, 14, kSteel);
        for (int i = 0; i < 4; ++i) {
            body.frame = Frame{{middle - 0.15f, 0.5f, -3.72f}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}}.Roll(20.0f + 90.0f * static_cast<float>(i));
            body.Block({0.21f, 0.0f, 0.0f}, {0.19f, 0.022f, 0.005f}, 0.004f, i % 2 == 0 ? kDark : end);
        }
        body.frame = {};
        body.Block({middle, belt - 0.16f, 1.47f}, {0.1f, 0.035f, 0.02f}, 0.014f, kHeadlight);
        Pane(14, 10, {0.08f, 0.12f, 0.16f, 0.5f}, [&](float across, float down) {
            const float side = across * 2.0f - 1.0f;
            const float turn = -0.1f + (kPi * 0.5f - 0.04f) * (1.0f - down);
            const float round = 1.0f - 0.22f * side * side;
            return Vec{middle + side * (room.right - room.left) * 0.5f, -0.36f + std::sin(turn) * 0.74f, 0.43f + std::max(std::cos(turn), 0.0f) * 0.87f * round};
        });
        for (const float side : {room.left, room.right}) {
            Pane(8, 3, {0.08f, 0.12f, 0.16f, 0.45f}, [&](float along, float down) {
                const float z = 0.46f - 1.2f * along;
                return Vec{side, room.roof - 0.02f + (belt - room.roof + 0.02f) * down, z};
            });
        }
    }

    void Coach::Craft() {
        if (kind == Plane) Airplane();
        else if (kind == Jet) Fighter();
        else Chopped();
    }
}
