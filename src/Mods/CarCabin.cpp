#include "CabinKit.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace BloodedVR::CarCabin {
    void Cabin::Dress() {
        const auto paint = [](float r, float g, float b, float gloss = 0.15f, float sharp = 12.0f) { return Finish{{r, g, b, 1.0f}, gloss, sharp}; };
        switch (kind) {
            case Tuner:
                skin.paint = {Canvas::Mix({0.1f, 0.1f, 0.11f, 1.0f}, accent, 0.7f), 0.7f, 18.0f};
                skin.insert = {Canvas::Mix({0.12f, 0.12f, 0.13f, 1.0f}, accent, 0.45f), 0.12f, 10.0f};
                skin.thread.base = Canvas::Mix(accent, kWhite, 0.2f);
                skin.trim = {Canvas::Mix({0.2f, 0.2f, 0.22f, 1.0f}, accent, 0.3f), 0.4f, 14.0f};
                break;
            case Sport:
                skin.paint = paint(0.52f, 0.54f, 0.58f, 0.7f, 16.0f);
                skin.dash = paint(0.17f, 0.12f, 0.09f);
                skin.lower = skin.seat = skin.door = paint(0.6f, 0.38f, 0.22f, 0.2f);
                skin.insert = paint(0.5f, 0.31f, 0.18f, 0.12f);
                skin.trim = paint(0.55f, 0.56f, 0.6f, 0.5f, 10.0f);
                skin.roof = paint(0.5f, 0.45f, 0.39f, 0.04f);
                skin.pillar = paint(0.44f, 0.39f, 0.33f, 0.08f);
                skin.floor = paint(0.2f, 0.15f, 0.11f, 0.02f);
                skin.thread = paint(0.86f, 0.78f, 0.66f, 0.0f);
                break;
            case Muscle:
                skin.dash = skin.lower = paint(0.075f, 0.075f, 0.08f, 0.35f, 18.0f);
                skin.trim = paint(0.42f, 0.2f, 0.085f, 0.4f, 16.0f);
                skin.seat = skin.door = paint(0.46f, 0.055f, 0.05f, 0.35f, 14.0f);
                skin.insert = paint(0.4f, 0.045f, 0.04f, 0.25f, 14.0f);
                skin.metal = kChrome;
                skin.roof = paint(0.62f, 0.6f, 0.54f, 0.04f);
                skin.pillar = paint(0.08f, 0.08f, 0.085f, 0.3f);
                skin.floor = paint(0.14f, 0.035f, 0.035f, 0.02f);
                skin.thread = paint(0.85f, 0.83f, 0.78f, 0.0f);
                skin.paint = paint(0.62f, 0.04f, 0.035f, 0.8f, 20.0f);
                room.header = 0.45f;
                break;
            case Super:
                skin.paint = paint(0.95f, 0.4f, 0.04f, 0.7f, 16.0f);
                skin.dash = paint(0.125f, 0.125f, 0.135f, 0.04f);
                skin.lower = skin.door = paint(0.09f, 0.09f, 0.1f, 0.06f);
                skin.trim = paint(0.95f, 0.42f, 0.05f, 0.45f, 14.0f);
                skin.insert = paint(0.85f, 0.36f, 0.04f, 0.1f);
                skin.thread = paint(1.0f, 0.5f, 0.1f, 0.0f);
                skin.roof = skin.pillar = paint(0.1f, 0.1f, 0.11f, 0.05f);
                room.header = 0.36f;
                room.roof = 0.2f;
                room.right = 1.16f;
                room.middle = 0.38f;
                room.mate = 0.76f;
                break;
            case Race:
                skin.paint = paint(0.82f, 0.82f, 0.85f, 0.5f, 16.0f);
                skin.dash = skin.lower = skin.door = kCarbonLight;
                skin.trim = paint(0.75f, 0.76f, 0.78f, 0.4f);
                skin.seat = paint(0.08f, 0.08f, 0.088f, 0.45f, 14.0f);
                skin.insert = paint(0.32f, 0.03f, 0.03f, 0.05f);
                skin.floor = paint(0.3f, 0.31f, 0.33f, 0.3f);
                skin.roof = paint(0.34f, 0.35f, 0.37f, 0.1f);
                skin.pillar = paint(0.3f, 0.31f, 0.33f, 0.1f);
                room.roof = 0.2f;
                room.header = 0.4f;
                break;
            case Rally:
                skin.paint = paint(0.08f, 0.2f, 0.62f, 0.6f, 16.0f);
                skin.dash = paint(0.1f, 0.105f, 0.12f, 0.05f);
                skin.lower = skin.door = paint(0.07f, 0.11f, 0.24f, 0.1f);
                skin.seat = paint(0.05f, 0.1f, 0.3f, 0.12f);
                skin.insert = paint(0.07f, 0.16f, 0.46f, 0.08f);
                skin.trim = paint(0.95f, 0.75f, 0.08f, 0.3f);
                skin.thread = paint(0.95f, 0.75f, 0.1f, 0.0f);
                skin.floor = paint(0.26f, 0.27f, 0.29f, 0.2f);
                skin.roof = paint(0.42f, 0.44f, 0.5f, 0.06f);
                skin.pillar = paint(0.1f, 0.15f, 0.34f, 0.1f);
                break;
            case Truck:
                skin.dash = paint(0.29f, 0.25f, 0.22f, 0.12f);
                skin.lower = skin.door = paint(0.4f, 0.34f, 0.28f, 0.1f);
                skin.trim = paint(0.36f, 0.18f, 0.08f, 0.45f, 16.0f);
                skin.seat = paint(0.3f, 0.2f, 0.13f, 0.12f);
                skin.insert = paint(0.38f, 0.27f, 0.18f, 0.05f);
                skin.metal = kChrome;
                skin.roof = paint(0.52f, 0.47f, 0.4f, 0.03f);
                skin.pillar = paint(0.42f, 0.37f, 0.31f, 0.06f);
                skin.floor = paint(0.1f, 0.095f, 0.09f, 0.05f);
                skin.paint = paint(0.05f, 0.2f, 0.48f, 0.7f, 18.0f);
                room = {-0.56f, 1.5f, -0.3f, 0.42f, 0.6f, 1.08f, -0.255f, -0.75f, -0.66f, 0.5f, 1.0f};
                stickAt = {0.42f, -0.8f, 0.34f};
                break;
            case Electric:
                skin.paint = paint(0.86f, 0.86f, 0.9f, 0.5f, 16.0f);
                skin.dash = paint(0.72f, 0.72f, 0.74f, 0.12f);
                skin.lower = skin.door = skin.seat = paint(0.74f, 0.74f, 0.76f, 0.14f);
                skin.insert = paint(0.64f, 0.64f, 0.67f, 0.06f);
                skin.trim = paint(0.6f, 0.43f, 0.27f, 0.2f);
                skin.thread = paint(0.45f, 0.45f, 0.48f, 0.0f);
                skin.pillar = paint(0.6f, 0.6f, 0.62f, 0.08f);
                skin.roof = paint(0.1f, 0.1f, 0.11f, 0.2f);
                skin.floor = paint(0.2f, 0.2f, 0.215f, 0.02f);
                room.roof = 0.27f;
                room.header = 0.36f;
                break;
            case Plane:
                skin.paint = paint(0.9f, 0.88f, 0.82f, 0.5f, 16.0f);
                skin.dash = paint(0.1f, 0.1f, 0.11f, 0.05f);
                skin.lower = skin.door = paint(0.52f, 0.42f, 0.3f, 0.08f);
                skin.seat = paint(0.42f, 0.25f, 0.13f, 0.2f);
                skin.insert = paint(0.5f, 0.32f, 0.18f, 0.12f);
                skin.trim = {Canvas::Mix({0.2f, 0.2f, 0.22f, 1.0f}, accent, 0.5f), 0.4f, 14.0f};
                skin.roof = paint(0.6f, 0.56f, 0.48f, 0.04f);
                skin.pillar = paint(0.84f, 0.82f, 0.76f, 0.2f);
                skin.floor = paint(0.2f, 0.18f, 0.16f, 0.03f);
                room = {-0.5f, 0.58f, -0.26f, 0.25f, 0.42f, 1.03f, -0.178f, -0.72f, -0.66f, 0.3f, 0.7f};
                stickAt = {-0.3f, -0.56f, 0.34f};
                break;
            case Jet:
                skin.paint = paint(0.46f, 0.49f, 0.53f, 0.3f, 12.0f);
                skin.dash = paint(0.07f, 0.075f, 0.085f, 0.03f);
                skin.lower = skin.door = paint(0.2f, 0.22f, 0.245f, 0.1f);
                skin.seat = paint(0.13f, 0.15f, 0.12f, 0.1f);
                skin.insert = paint(0.2f, 0.23f, 0.17f, 0.06f);
                skin.trim = paint(0.3f, 0.32f, 0.35f, 0.3f);
                skin.floor = paint(0.14f, 0.15f, 0.165f, 0.05f);
                room = {-0.5f, 0.58f, -0.24f, 0.3f, 0.5f, 1.03f, -0.178f, -0.72f, -0.66f, 0.3f, 0.7f};
                stickAt = {-0.4f, -0.5f, 0.16f};
                break;
            case Copter:
                skin.paint = {Canvas::Mix({0.1f, 0.1f, 0.12f, 1.0f}, accent, 0.65f), 0.6f, 16.0f};
                skin.dash = paint(0.1f, 0.105f, 0.115f, 0.06f);
                skin.lower = skin.door = paint(0.27f, 0.28f, 0.31f, 0.1f);
                skin.seat = paint(0.12f, 0.12f, 0.13f, 0.12f);
                skin.insert = {Canvas::Mix({0.14f, 0.14f, 0.15f, 1.0f}, accent, 0.4f), 0.1f, 10.0f};
                skin.roof = paint(0.33f, 0.34f, 0.37f, 0.05f);
                skin.pillar = paint(0.12f, 0.12f, 0.13f, 0.15f);
                room = {-0.56f, 1.24f, -0.44f, 0.36f, 0.34f, 1.0f, -0.4f, -0.72f, -0.66f, 0.36f, 0.72f};
                stickAt = {-0.33f, -0.6f, 0.06f};
                break;
            default:
                break;
        }
        if (kind == Race || kind == Rally) stickAt = {0.3f, -0.56f, 0.4f};
    }

    void Cabin::Shell() {
        const float low = -fit.floor;
        const std::vector<float> across = Steps(room.left - 0.02f, room.right + 0.02f, 14);
        Sweep({{low, -1.1f}, {low, -0.4f}, {low, 0.0f}, {low, 0.4f}, {low, 0.7f}, {low + 0.03f, 0.84f}, {low + 0.16f, 0.98f}, {low + 0.4f, 1.05f}, {-0.3f, 1.06f}, {room.dash - 0.012f, 1.04f}}, across, skin.floor);
        Sweep({{low, room.back + 0.12f}, {-0.6f, room.back + 0.05f}, {-0.36f, room.back - 0.02f}, {room.belt - 0.02f, room.back - 0.06f}, {room.belt, room.back - 0.12f}, {room.belt + 0.02f, room.back - 0.45f}}, across, skin.lower);
        Door(room.left, 1.0f);
        Door(room.right, -1.0f);
    }

    void Cabin::Door(float x, float inward) {
        const float low = -fit.floor;
        const std::vector<std::array<float, 2>> shape = {{-0.02f, room.belt + 0.002f}, {0.022f, room.belt + 0.004f}, {0.036f, room.belt - 0.008f}, {0.04f, room.belt - 0.035f}, {0.03f, room.belt - 0.09f},
                                                         {0.018f, room.belt - 0.17f}, {0.018f, -0.55f}, {0.04f, -0.6f}, {0.05f, -0.68f}, {0.045f, low + 0.05f}, {0.03f, low}};
        const std::vector<float> along = Steps(room.back - 0.4f, 1.08f, 17);
        std::vector<Clay::Row> rows;
        for (const auto& [deep, y] : shape) {
            Clay::Row row;
            for (const float z : along) row.push_back({x + inward * deep, y + 0.03f * Soft(0.5f, 0.95f, z) * Soft(-0.5f, -0.25f, y), z});
            rows.push_back(row);
        }
        body.frame = {};
        body.Loft(rows, skin.door);
        const float middle = x + inward * 0.03f;
        Clay::Row upper;
        Clay::Row lower;
        for (const float z : Steps(-0.34f, 0.56f, 8)) {
            upper.push_back({middle + inward * 0.012f, room.belt - 0.055f, z});
            lower.push_back({middle + inward * 0.0f, room.belt - 0.135f, z});
        }
        body.Loft({upper, lower}, kind == Race ? kCarbonLight : skin.insert);
        body.Tube(upper, 0.0022f, 5, skin.thread);
        body.Tube(lower, 0.0022f, 5, skin.thread);
        if (kind == Race) {
            body.Tube({{middle + inward * 0.02f, -0.42f, 0.1f}, {middle + inward * 0.05f, -0.45f, 0.14f}, {middle + inward * 0.05f, -0.45f, 0.26f}, {middle + inward * 0.02f, -0.42f, 0.3f}}, 0.009f, 8, {kRed, 0.1f, 10.0f});
            return;
        }
        if (kind == Jet) return;
        body.Block({middle + inward * 0.03f, -0.475f, 0.06f}, {0.036f, 0.022f, 0.21f}, 0.018f, skin.door);
        body.Block({middle + inward * 0.03f, -0.462f, 0.04f}, {0.03f, 0.014f, 0.17f}, 0.012f, skin.insert);
        body.Tube(Curve({{middle, -0.44f, 0.3f}, {middle + inward * 0.045f, -0.435f, 0.33f}, {middle + inward * 0.045f, -0.415f, 0.42f}, {middle, -0.4f, 0.46f}}, 4), 0.01f, 8, skin.metal);
        body.Block({middle + inward * 0.006f, -0.36f, 0.4f}, {0.008f, 0.012f, 0.045f}, 0.005f, skin.metal);
        for (const float z : {0.1f, 0.15f}) body.Block({middle + inward * 0.04f, -0.448f, z + 0.04f}, {0.011f, 0.005f, 0.017f}, 0.003f, kPlastic);
        const Frame speaker{{middle + inward * 0.024f, -0.69f, 0.5f}, {0, 0, -inward}, {0, 1, 0}, {-inward, 0, 0}};
        body.frame = speaker;
        body.Spin({}, {{0.001f, -0.002f}, {0.066f, 0.0f}}, 24, kRubber);
        body.Spin({}, {{0.064f, 0.0f}, {0.07f, -0.007f}, {0.078f, -0.002f}, {0.08f, 0.012f}}, 28, skin.metal);
        for (int ring = 1; ring < 4; ++ring) body.Torus({0, 0, -0.003f}, 0.015f * static_cast<float>(ring), 0.0018f, 0.0f, 2.0f * kPi, 20, 4, kSteel);
        body.frame = {};
    }

    void Cabin::Roof() {
        const float top = room.roof;
        for (const float side : {room.left, room.right}) {
            const float in = side < 0.0f ? 1.0f : -1.0f;
            const Clay::Row line = Curve({{side - in * 0.01f, room.dash - 0.05f, room.cowl - 0.02f}, {side + in * 0.03f, Between({0, room.dash, 0}, {0, top, 0}, 0.55f).y, room.header + (room.cowl - room.header) * 0.44f},
                                          {side + in * 0.07f, top - 0.015f, room.header}, {side + in * 0.075f, top + 0.005f, 0.0f}, {side + in * 0.07f, top - 0.01f, -0.45f}, {side + in * 0.02f, room.belt, room.back - 0.42f}}, 6);
            body.frame = {};
            body.Tube(line, 0.03f, 10, skin.pillar);
            body.Tube({{side + in * 0.01f, room.belt - 0.02f, -0.36f}, {side + in * 0.075f, top, -0.33f}}, 0.036f, 10, skin.pillar);
        }
        const float left = room.left + 0.06f;
        const float right = room.right - 0.06f;
        const auto dome = [&](Vec at) {
            const float share = (at.x - left) / (right - left) * 2.0f - 1.0f;
            at.y += 0.03f * (1.0f - share * share);
            return at;
        };
        const std::vector<float> across = Steps(left, right, 12);
        if (kind != Electric) Sweep({{top - 0.02f, room.header + 0.03f}, {top + 0.005f, room.header - 0.06f}, {top + 0.02f, 0.1f}, {top + 0.02f, -0.2f}, {top, -0.5f}, {top - 0.03f, -0.68f}}, across, skin.roof, dome);
        for (const float z : {room.header + 0.01f, -0.6f}) {
            Clay::Row bar;
            for (const float x : across) bar.push_back(dome({x, top - 0.02f, z}));
            body.Tube(bar, 0.022f, 8, skin.pillar);
        }
        if (kind == Electric) {
            Clay::Row bar;
            for (const float x : across) bar.push_back(dome({x, top, -0.12f}));
            body.Tube(bar, 0.02f, 8, skin.pillar);
        }
        if (kind == Race || kind == Rally) return;
        const float half = std::min((right - left) * 0.2f, 0.2f);
        for (const float x : {left + half + 0.05f, right - half - 0.05f}) {
            body.frame = Place(dome({x, top - 0.028f, room.header - 0.05f})).Pitch(-7.0f);
            body.Block({0, 0, 0}, {half, 0.009f, 0.075f}, 0.009f, skin.roof);
            body.Tube({{-half * 0.9f, -0.002f, 0.07f}, {half * 0.9f, -0.002f, 0.07f}}, 0.004f, 6, skin.metal);
        }
        body.frame = {};
    }

    void Cabin::Dash(const std::vector<std::pair<Profile, Finish>>& bands, float hood, float lift) {
        const std::vector<float> across = Steps(room.left, room.right, 44);
        for (const auto& [profile, finish] : bands) {
            Sweep(profile, across, finish, [&](Vec at) {
                const float over = Bump(at.x, 0.0f, 0.17f) * Soft(0.95f, 0.72f, at.z) * Soft(-0.27f, -0.2f, at.y);
                at.y += lift * over;
                at.z -= hood * over;
                const float side = std::max(Soft(room.left + 0.09f, room.left, at.x), Soft(room.right - 0.09f, room.right, at.x));
                at.z -= 0.035f * side * Soft(1.0f, 0.7f, at.z);
                return at;
            });
        }
    }

    void Cabin::Tunnel(float top, float wide) {
        const float low = -fit.floor;
        const float x = room.middle;
        const std::vector<std::array<float, 2>> shape = {{-wide - 0.03f, low}, {-wide - 0.012f, top - 0.05f}, {-wide, top - 0.014f}, {-wide + 0.014f, top}, {wide - 0.014f, top}, {wide, top - 0.014f}, {wide + 0.012f, top - 0.05f}, {wide + 0.03f, low}};
        std::vector<Clay::Row> rows;
        for (const auto& [side, y] : shape) {
            Clay::Row row;
            for (const float z : Steps(room.back + 0.1f, 0.76f, 9)) row.push_back({x + side, y + (y > low + 0.01f ? 0.06f * Soft(0.45f, 0.72f, z) : 0.0f), z});
            rows.push_back(row);
        }
        body.frame = {};
        body.Loft(rows, skin.lower);
        body.Block({x, top + 0.045f, -0.24f}, {wide * 0.86f, 0.045f, 0.17f}, 0.03f, skin.seat);
        body.Block({x, top + 0.088f, -0.24f}, {wide * 0.62f, 0.006f, 0.14f}, 0.006f, skin.insert);
        for (const float z : {0.02f, 0.115f}) {
            body.frame = {{x, top + 0.001f, z}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
            body.Spin({}, {{0.001f, 0.0f}, {0.034f, 0.0f}}, 20, kHole);
            body.Spin({}, {{0.034f, 0.0f}, {0.037f, -0.005f}, {0.042f, -0.003f}, {0.043f, 0.004f}}, 22, skin.metal);
        }
        body.frame = {};
    }

    void Cabin::Boot(const Vec& at, const Finish& finish) {
        body.frame = {at, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
        body.Spin({}, {{0.012f, -0.055f}, {0.019f, -0.048f}, {0.021f, -0.038f}, {0.03f, -0.033f}, {0.031f, -0.024f}, {0.043f, -0.018f}, {0.046f, -0.008f}, {0.056f, 0.0f}}, 18, finish);
        body.Spin({}, {{0.055f, 0.0f}, {0.058f, -0.005f}, {0.064f, -0.003f}, {0.066f, 0.004f}}, 20, skin.metal);
        body.frame = {};
    }

    void Cabin::Seat(float x, bool racing) {
        const Finish shell = racing ? Finish{{0.07f, 0.07f, 0.078f, 1.0f}, 0.5f, 14.0f} : skin.seat;
        const float y = room.seat;
        body.frame = Place({x, y, 0.0f}).Pitch(-9.0f);
        body.Block({0, -0.075f, 0.02f}, {0.2f, 0.075f, 0.25f}, 0.045f, skin.seat);
        body.Block({0, -0.002f, 0.03f}, {0.125f, 0.01f, 0.21f}, 0.009f, skin.insert);
        for (const float side : {-1.0f, 1.0f}) {
            body.Block({side * 0.205f, racing ? 0.03f : -0.02f, 0.0f}, {0.04f, racing ? 0.13f : 0.085f, 0.24f}, 0.036f, shell);
            body.Tube({{side * 0.127f, 0.007f, -0.17f}, {side * 0.127f, 0.007f, 0.23f}}, 0.0022f, 5, skin.thread);
        }
        for (const float z : {-0.08f, 0.03f, 0.14f}) body.Tube({{-0.122f, 0.0085f, z}, {0.122f, 0.0085f, z}}, 0.0018f, 5, skin.seat);
        body.frame = Back(x);
        body.Block({0, 0.27f, 0.0f}, {0.2f, 0.3f, 0.055f}, 0.045f, shell);
        body.Block({0, 0.26f, 0.055f}, {0.125f, 0.25f, 0.01f}, 0.009f, skin.insert);
        for (const float side : {-1.0f, 1.0f}) {
            body.Block({side * 0.2f, 0.2f, 0.045f}, {0.04f, 0.21f, 0.085f}, 0.036f, shell);
            body.Block({side * 0.2f, 0.47f, racing ? 0.05f : 0.02f}, {0.045f, 0.09f, racing ? 0.08f : 0.05f}, 0.04f, shell);
            body.Tube({{side * 0.127f, 0.02f, 0.063f}, {side * 0.127f, 0.5f, 0.063f}}, 0.0022f, 5, skin.thread);
        }
        for (int i = 1; i < 5; ++i) body.Tube({{-0.122f, 0.1f * static_cast<float>(i), 0.065f}, {0.122f, 0.1f * static_cast<float>(i), 0.065f}}, 0.0018f, 5, skin.seat);
        if (racing) {
            body.Block({0, 0.64f, 0.0f}, {0.15f, 0.1f, 0.05f}, 0.045f, shell);
            body.Block({0, 0.63f, 0.045f}, {0.09f, 0.07f, 0.012f}, 0.01f, skin.insert);
            for (const float side : {-1.0f, 1.0f}) body.Block({side * 0.06f, 0.535f, 0.045f}, {0.022f, 0.014f, 0.012f}, 0.008f, kHole);
        } else {
            for (const float side : {-0.05f, 0.05f}) body.Rod({side, 0.54f, 0.0f}, {side, 0.64f, 0.005f}, 0.006f, 0.006f, 8, kSteel);
            body.Block({0, 0.68f, 0.008f}, {0.125f, 0.075f, 0.045f}, 0.04f, skin.seat);
            body.Block({0, 0.68f, 0.05f}, {0.085f, 0.05f, 0.007f}, 0.006f, skin.insert);
        }
        body.frame = {};
    }

    void Cabin::Belt(float x) {
        const Finish webbing{kind == Race ? Colour{0.75f, 0.06f, 0.05f, 1.0f} : Colour{0.95f, 0.75f, 0.08f, 1.0f}, 0.05f, 8.0f};
        body.frame = Back(x);
        for (const float side : {-1.0f, 1.0f}) {
            const float top = side * 0.06f;
            body.Loft({{{top - 0.024f, 0.55f, 0.07f}, {top - 0.024f, 0.3f, 0.09f}, {side * 0.045f - 0.024f, 0.12f, 0.12f}, {-0.024f + side * 0.02f, 0.05f, 0.17f}},
                       {{top + 0.024f, 0.55f, 0.07f}, {top + 0.024f, 0.3f, 0.09f}, {side * 0.045f + 0.024f, 0.12f, 0.12f}, {0.024f + side * 0.02f, 0.05f, 0.17f}}}, webbing);
            body.Block({top, 0.32f, 0.093f}, {0.028f, 0.018f, 0.004f}, 0.003f, kChrome);
        }
        body.Block({0, 0.045f, 0.18f}, {0.03f, 0.03f, 0.012f}, 0.01f, kChrome);
        body.Block({0, 0.045f, 0.192f}, {0.014f, 0.014f, 0.004f}, 0.004f, {kRed, 0.3f, 12.0f});
        body.frame = {};
    }

    void Cabin::Mirror() {
        const Vec at{room.middle - 0.02f, room.roof - 0.095f, room.header + 0.06f};
        body.frame = {};
        body.Rod({at.x, room.roof - 0.01f, room.header + 0.03f}, at, 0.012f, 0.009f, 8, kPlastic);
        const Frame face = Place(at).Yaw(std::atan2(at.x, at.z) * 0.62f * 180.0f / kPi).Pitch(-7.0f);
        body.frame = face;
        body.Block({0, 0, 0.012f}, {0.125f, 0.034f, 0.015f}, 0.014f, kPlastic);
        Mark(face.Move({0, 0, -0.0045f}), [&](Painter& paint) {
            paint.Box({-0.116f, -0.027f, 0.232f, 0.054f}, 0.012f, {0.33f, 0.4f, 0.48f, 1.0f});
            paint.depth = -0.0006f;
            paint.Box({-0.112f, -0.027f, 0.224f, 0.026f}, 0.01f, {0.2f, 0.22f, 0.24f, 1.0f});
            paint.depth = -0.0012f;
            for (const float x : {-0.06f, 0.055f}) paint.Box({x - 0.024f, -0.024f, 0.048f, 0.03f}, 0.009f, {0.08f, 0.08f, 0.09f, 1.0f});
            paint.depth = -0.0018f;
            paint.Shape({{0.02f, 0.026f}, {0.045f, 0.026f}, {0.005f, -0.026f}, {-0.02f, -0.026f}}, {1.0f, 1.0f, 1.0f, 0.1f});
        });
        body.frame = {};
    }

    void Cabin::Pedals() {
        const auto pedal = [&](Clay& clay, const Vec& at, float wide, float high, const Finish& finish) {
            clay.frame = Place(at).Pitch(28.0f);
            clay.Block({0, 0, 0}, {wide, high, 0.007f}, 0.006f, finish);
            for (const float y : {-0.6f, -0.2f, 0.2f, 0.6f}) clay.Block({0, y * high, -0.008f}, {wide * 0.8f, 0.004f, 0.003f}, 0.002f, kRubber);
            clay.Rod({0, high * 0.6f, 0.01f}, {0, high + 0.2f, 0.03f}, 0.009f, 0.009f, 6, kSteel);
        };
        gasAt.y = brakeAt.y = -fit.floor + 0.12f;
        pedal(gas, gasAt, 0.027f, 0.07f, skin.metal);
        pedal(brake, brakeAt, 0.04f, 0.034f, skin.metal);
        if (kind == Electric || kind == Super) return;
        pedal(body, {brakeAt.x - 0.12f, brakeAt.y, brakeAt.z}, 0.036f, 0.034f, skin.metal);
        body.frame = {};
    }

    void Cabin::Cage(const Finish& paint) {
        const float top = room.roof - 0.03f;
        body.frame = {};
        for (const float side : {room.left, room.right}) {
            const float in = side < 0.0f ? 1.0f : -1.0f;
            body.Tube(Curve({{side + in * 0.07f, -fit.floor, 0.66f}, {side + in * 0.07f, -0.3f, 0.78f}, {side + in * 0.1f, top - 0.12f, 0.56f}, {side + in * 0.12f, top, room.header - 0.05f}, {side + in * 0.12f, top, -0.3f}, {side + in * 0.1f, top - 0.06f, -0.4f}, {side + in * 0.09f, -fit.floor, -0.46f}}, 6), 0.019f, 10, paint);
            body.Tube({{side + in * 0.075f, -fit.floor + 0.1f, 0.6f}, {side + in * 0.09f, -0.42f, -0.42f}}, 0.017f, 8, paint);
            body.Tube({{side + in * 0.075f, -0.44f, 0.66f}, {side + in * 0.09f, -fit.floor + 0.1f, -0.42f}}, 0.017f, 8, paint);
        }
        const float left = room.left + 0.12f;
        const float right = room.right - 0.12f;
        body.Tube({{left, top, room.header - 0.05f}, {right, top, room.header - 0.05f}}, 0.019f, 10, paint);
        body.Tube({{left, top - 0.05f, -0.4f}, {right, top - 0.05f, -0.4f}}, 0.019f, 10, paint);
        body.Tube({{left, top - 0.05f, -0.4f}, {right, -0.45f, -0.44f}}, 0.017f, 8, paint);
        body.Tube({{left - 0.03f, -0.22f, -0.42f}, {right + 0.03f, -0.22f, -0.42f}}, 0.017f, 8, paint);
        body.Tube({{left, top, room.header - 0.07f}, {right, top - 0.01f, -0.36f}}, 0.015f, 8, paint);
    }

    void Cabin::Hood(float low, float scoop) {
        const float middle = (room.left + room.right) * 0.5f;
        const std::vector<float> across = Steps(room.left - 0.06f, room.right + 0.06f, 30);
        Profile line;
        for (const float z : Steps(room.cowl + 0.03f, 2.15f, 12)) line.push_back({room.dash - 0.035f - low * Soft(1.1f, 2.4f, z), z});
        Sweep(line, across, skin.paint, [&](Vec at) {
            const float share = (at.x - middle) / (room.right - room.left) * 2.0f;
            at.y -= 0.05f * share * share * share * share;
            at.y += scoop * Bump(at.x, middle, 0.24f) * Soft(1.22f, 1.3f, at.z) * Soft(2.0f, 1.6f, at.z);
            return at;
        });
    }

    void Cabin::SideMirrors() {
        for (const float side : {room.left, room.right}) {
            const float out = side < 0.0f ? -1.0f : 1.0f;
            const bool tall = kind == Truck;
            const Vec at{side + out * (tall ? 0.24f : 0.13f), room.belt + (tall ? 0.14f : 0.05f), side < 0.0f ? 0.72f : 0.8f};
            const Frame face = Place(at).Yaw(out < 0.0f ? -24.0f : 38.0f);
            body.frame = {};
            body.Rod({side, room.belt + 0.01f, at.z + 0.04f}, at + Vec{0, tall ? -0.12f : -0.02f, 0.03f}, 0.014f, 0.011f, 8, kPlastic);
            if (tall) body.Rod({side, room.belt + 0.3f, at.z - 0.06f}, at + Vec{0, 0.13f, 0.03f}, 0.012f, 0.01f, 8, kPlastic);
            body.frame = face;
            const float wide = tall ? 0.075f : 0.085f;
            const float high = tall ? 0.16f : 0.052f;
            body.Block({0, 0, 0.028f}, {wide, high, 0.03f}, 0.026f, kind == Truck ? kChrome : skin.paint);
            Mark(face.Move({0, 0, -0.0035f}), [&](Painter& paint) {
                const float w = wide * 0.86f;
                const float h = high * 0.86f;
                paint.Box({-w, -h, w * 2.0f, h * 2.0f}, 0.012f, {0.36f, 0.43f, 0.51f, 1.0f});
                paint.depth = -0.0006f;
                paint.Box({-w, -h, w * 2.0f, h * 0.95f}, 0.012f, {0.24f, 0.26f, 0.27f, 1.0f});
                paint.depth = -0.0012f;
                paint.Shape({{w * 0.1f, h}, {w * 0.5f, h}, {-w * 0.1f, -h}, {-w * 0.5f, -h}}, {1.0f, 1.0f, 1.0f, 0.1f});
            });
        }
        body.frame = {};
    }

    void Cabin::Guard() {
        const float low = -fit.floor;
        const float left = room.left + 0.06f;
        const float right = room.right - 0.06f;
        const Finish none{{0, 0, 0, 1}, 0.0f, 1.0f};
        guard.Loft({{{left, low, -0.55f}, {right, low, -0.55f}}, {{left, low, 0.8f}, {right, low, 0.8f}}}, none);
        guard.Loft({{{left, low, 0.8f}, {right, low, 0.8f}}, {{left, -0.5f, 0.92f}, {right, -0.5f, 0.92f}}}, none);
        guard.Loft({{{right, low, -0.5f}, {right, low, 0.8f}}, {{right, room.belt - 0.08f, -0.5f}, {right, room.belt - 0.08f, 0.8f}}}, none);
    }

    void Cabin::Make() {
        switch (kind) {
            case Tuner: return MakeTuner();
            case Sport: return MakeSport();
            case Muscle: return MakeMuscle();
            case Super: return MakeSuper();
            case Race: return MakeRace();
            case Rally: return MakeRally();
            case Truck: return MakeTruck();
            case Bike: return MakeBike();
            case Chopper: return MakeChopper();
            case Plane: return MakePlane();
            case Jet: return MakeJet();
            case Copter: return MakeCopter();
            default: return MakeElectric();
        }
    }

    Inside Build(int kind, const Colour& accent, const Fit& fit) { return Cabin(kind, accent, fit).Finished(); }

    std::array<float, 2> Lever(int kind, int gear) {
        if (kind >= Electric || kind == Bike || kind == Chopper) return {0.0f, 0.0f};
        if (kind == Race || kind == Rally) return {0.0f, gear < 0 ? 12.0f : 0.0f};
        if (gear == 0) return {0.0f, 0.0f};
        if (gear < 0) return {-14.0f, -11.0f};
        const int gate = std::min((gear - 1) / 2, 3);
        return {static_cast<float>(gate - 1) * 8.0f, gear % 2 == 1 ? 11.0f : -11.0f};
    }
}
