#include "BodyKit.hpp"

namespace BloodedVR::CarBody {
    namespace {
        const Finish kLamp{{0.93f, 0.96f, 1.0f, 1.0f}, 0.6f, 12.0f};
        const Finish kWarm{{1.0f, 0.93f, 0.74f, 1.0f}, 0.6f, 12.0f};
        const Finish kTail{{0.9f, 0.06f, 0.05f, 1.0f}, 0.5f, 12.0f};
        const Finish kBlink{{1.0f, 0.5f, 0.06f, 1.0f}, 0.4f, 12.0f};
        const Finish kGloss{{0.035f, 0.035f, 0.04f, 1.0f}, 0.7f, 12.0f};
        constexpr float kOut = 0.006f;
    }

    void Coach::Wheel(float radius, float deep, const Finish& rim, int spokes) {
        const Frame side{{0, 0, 0}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}};
        const float half = deep * 0.5f;
        const float bead = radius * (kind == Truck || kind == Rally ? 0.64f : 0.74f);
        tyre.change = {};
        tyre.frame = side;
        tyre.Spin({}, {{bead, -half * 0.86f}, {radius * 0.86f, -half}, {radius * 0.965f, -half * 0.92f}, {radius, -half * 0.7f}, {radius, half * 0.7f}, {radius * 0.965f, half * 0.92f}, {radius * 0.86f, half}, {bead, half * 0.86f}}, 36, {{0.06f, 0.06f, 0.066f, 1.0f}, 0.1f, 10.0f});
        for (const float way : {-1.0f, 1.0f}) {
            const float face = way * half * 0.8f;
            tyre.frame = side;
            tyre.Spin({}, {{bead, way * half * 0.86f}, {bead * 0.97f, way * half * 0.95f}, {bead * 0.9f, way * half * 0.9f}, {bead * 0.88f, way * half * 0.3f}}, 32, rim);
            tyre.Spin({}, {{bead * 0.9f, way * half * 0.3f}, {0.001f, way * half * 0.26f}}, 24, kHole);
            tyre.Spin({}, {{bead * 0.62f, way * half * 0.36f}, {bead * 0.3f, way * half * 0.38f}}, 24, kSteel);
            for (int i = 0; i < spokes; ++i) {
                tyre.frame = side.Roll(360.0f * static_cast<float>(i) / static_cast<float>(spokes));
                const float thick = bead * std::clamp(0.62f / static_cast<float>(spokes), 0.05f, 0.16f);
                tyre.Block({bead * 0.52f, 0.0f, face * 0.86f}, {bead * 0.42f, thick, half * 0.07f}, 0.006f, rim);
            }
            tyre.frame = side;
            tyre.Spin({}, {{bead * 0.24f, face * 0.7f}, {bead * 0.22f, face * 1.04f}, {0.001f, face * 1.1f}}, 16, kind == Muscle || kind == Truck ? kChrome : kGloss);
        }
    }

    void Coach::Lamps() {
        const float z = lines.nose;
        const float edge = Edge(z);
        const auto front = [&](float out, float down, float lift) {
            Vec at = Ahead(middle + out * edge, down);
            at.z += lift;
            return at;
        };
        const auto panel = [&](float from, float to, float high, float low, const Finish& finish, float lift = kOut, float slant = 0.0f) {
            Patch(16, 5, finish, [&, from, to, high, low, lift, slant](float along, float down) {
                const float out = from + (to - from) * along;
                return front(out, high + (low - high) * down + slant * std::fabs(out) , lift);
            });
        };
        const auto disc = [&](float out, float down, float radius, const Finish& ring, const Finish& glow) {
            const Vec at = front(out, down, 0.0f);
            body.frame = Frame{at, {1, 0, 0}, {0, 1, 0}, {0, 0, -1}};
            body.Spin({}, {{radius * 1.18f, 0.03f}, {radius * 1.18f, -0.012f}, {radius, -0.016f}, {radius * 0.96f, -0.006f}}, 26, ring);
            body.Spin({}, {{radius * 0.96f, -0.006f}, {radius * 0.6f, -0.013f}, {0.001f, -0.017f}}, 22, glow);
            body.frame = {};
        };
        switch (kind) {
            case Tuner:
                panel(-0.5f, 0.5f, 0.42f, 0.84f, kHole);
                for (const float side : {-1.0f, 1.0f}) {
                    panel(side * 0.5f, side * 0.93f, 0.02f, 0.27f, kGloss, kOut, 0.05f);
                    panel(side * 0.55f, side * 0.9f, 0.05f, 0.17f, kLamp, kOut * 2.0f, 0.05f);
                    panel(side * 0.6f, side * 0.92f, 0.5f, 0.78f, kHole);
                }
                for (const float down : {0.52f, 0.63f, 0.74f}) panel(-0.48f, 0.48f, down, down + 0.018f, kPlastic, kOut * 2.2f);
                panel(-0.48f, 0.48f, 0.44f, 0.47f, {accent, 0.5f, 12.0f}, kOut * 2.5f);
                break;
            case Sport:
                panel(-0.42f, 0.42f, 0.34f, 0.8f, kHole);
                for (const float out : Steps(-0.38f, 0.38f, 12)) panel(out - 0.007f, out + 0.007f, 0.35f, 0.79f, kSteel, kOut * 2.0f);
                for (const float side : {-1.0f, 1.0f}) {
                    panel(side * 0.52f, side * 0.94f, 0.02f, 0.3f, kGloss);
                    panel(side * 0.56f, side * 0.72f, 0.07f, 0.24f, kLamp, kOut * 2.0f);
                    panel(side * 0.76f, side * 0.91f, 0.07f, 0.24f, kLamp, kOut * 2.0f);
                    panel(side * 0.55f, side * 0.92f, 0.6f, 0.86f, kHole);
                }
                break;
            case Muscle:
                panel(-0.93f, 0.93f, 0.08f, 0.5f, kHole);
                for (const float down : {0.16f, 0.25f, 0.34f, 0.43f}) panel(-0.56f, 0.56f, down, down + 0.02f, kSteel, kOut * 2.0f);
                for (const float side : {-1.0f, 1.0f}) {
                    disc(side * 0.64f, 0.29f, 0.05f, kChrome, kWarm);
                    disc(side * 0.83f, 0.29f, 0.05f, kChrome, kWarm);
                    panel(side * 0.6f, side * 0.84f, 0.76f, 0.86f, kBlink);
                }
                panel(-0.97f, 0.97f, 0.54f, 0.7f, kChrome, 0.022f);
                break;
            case Super:
                panel(-0.3f, 0.3f, 0.62f, 0.92f, kHole);
                for (const float side : {-1.0f, 1.0f}) {
                    panel(side * 0.38f, side * 0.95f, 0.36f, 0.86f, kHole, kOut, -0.06f);
                    panel(side * 0.5f, side * 0.95f, 0.06f, 0.2f, kGloss, kOut, 0.03f);
                    panel(side * 0.54f, side * 0.93f, 0.08f, 0.12f, kLamp, kOut * 2.2f, 0.03f);
                    panel(side * 0.8f, side * 0.9f, 0.14f, 0.28f, kLamp, kOut * 2.2f);
                }
                break;
            case Race:
                panel(-0.6f, 0.6f, 0.4f, 0.84f, kHole);
                for (const float side : {-1.0f, 1.0f}) {
                    panel(side * 0.56f, side * 0.94f, 0.03f, 0.3f, kGloss);
                    for (const float out : {0.64f, 0.75f, 0.86f}) disc(side * out, 0.18f, 0.03f, kGloss, {{1.0f, 0.9f, 0.45f, 1.0f}, 0.5f, 12.0f});
                    panel(side * 0.66f, side * 0.92f, 0.5f, 0.82f, kHole);
                }
                break;
            case Rally:
                panel(-0.5f, 0.5f, 0.1f, 0.32f, kHole);
                panel(-0.56f, 0.56f, 0.52f, 0.86f, kHole);
                for (const float side : {-1.0f, 1.0f}) {
                    panel(side * 0.56f, side * 0.93f, 0.05f, 0.36f, kGloss);
                    panel(side * 0.6f, side * 0.88f, 0.09f, 0.3f, kLamp, kOut * 2.0f);
                    disc(side * 0.76f, 0.66f, 0.045f, kPlastic, {{1.0f, 0.85f, 0.25f, 1.0f}, 0.5f, 12.0f});
                }
                for (const float out : {-0.42f, -0.14f, 0.14f, 0.42f}) {
                    const Vec foot{middle + out * edge, Top(middle + out * edge, z - 0.26f) + 0.07f, z - 0.2f};
                    body.frame = Frame{foot, {1, 0, 0}, {0, 1, 0}, {0, 0, -1}};
                    body.Spin({}, {{0.001f, 0.06f}, {0.05f, 0.045f}, {0.066f, 0.0f}, {0.066f, -0.01f}, {0.058f, -0.012f}}, 22, kGloss);
                    body.Spin({}, {{0.058f, -0.012f}, {0.001f, -0.02f}}, 20, kWarm);
                    body.frame = {};
                }
                break;
            case Truck:
                panel(-0.56f, 0.56f, 0.04f, 0.5f, kChrome, 0.016f);
                panel(-0.52f, 0.52f, 0.08f, 0.46f, kHole, 0.022f);
                for (const float down : {0.16f, 0.27f, 0.38f}) panel(-0.52f, 0.52f, down - 0.015f, down + 0.015f, kChrome, 0.03f);
                for (const float side : {-1.0f, 1.0f}) {
                    panel(side * 0.6f, side * 0.95f, 0.06f, 0.4f, kChrome, 0.008f);
                    panel(side * 0.63f, side * 0.92f, 0.09f, 0.3f, kWarm, 0.016f);
                    panel(side * 0.63f, side * 0.92f, 0.32f, 0.38f, kBlink, 0.016f);
                }
                panel(-0.98f, 0.98f, 0.58f, 0.82f, kChrome, 0.05f);
                panel(-0.3f, 0.3f, 0.64f, 0.77f, kHole, 0.056f);
                break;
            default:
                panel(-0.95f, 0.95f, 0.1f, 0.21f, kGloss);
                panel(-0.93f, 0.93f, 0.13f, 0.155f, kLamp, kOut * 2.0f);
                for (const float side : {-1.0f, 1.0f}) panel(side * 0.62f, side * 0.92f, 0.1f, 0.22f, kLamp, kOut * 2.0f);
                panel(-0.6f, 0.6f, 0.72f, 0.9f, kPlastic);
                break;
        }
    }

    void Coach::Rear() {
        const float edge = Edge(lines.tail);
        const auto panel = [&](float from, float to, float high, float low, const Finish& finish, float lift = kOut) {
            Patch(16, 5, finish, [&, from, to, high, low, lift](float along, float down) {
                Vec at = Behind(middle + (from + (to - from) * along) * edge, high + (low - high) * down);
                at.z -= lift;
                return at;
            });
        };
        const auto pipe = [&](float out, float down, float radius, const Finish& finish) {
            const Vec at = Behind(middle + out * edge, down);
            body.frame = Frame{{at.x, at.y, at.z}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            body.Spin({}, {{radius, 0.1f}, {radius * 1.05f, -0.035f}, {radius * 0.94f, -0.045f}, {radius * 0.84f, -0.03f}, {radius * 0.8f, 0.03f}}, 20, finish);
            body.Spin({}, {{radius * 0.82f, 0.0f}, {0.001f, 0.01f}}, 16, kHole);
            body.frame = {};
        };
        switch (kind) {
            case Tuner:
                for (const float side : {-1.0f, 1.0f}) {
                    for (const float out : {0.6f, 0.82f}) {
                        const Vec at = Behind(middle + side * out * edge, 0.24f);
                        body.frame = Place(at);
                        body.Spin({}, {{0.064f, 0.02f}, {0.064f, -0.01f}, {0.05f, -0.014f}}, 24, kGloss);
                        body.Spin({}, {{0.05f, -0.014f}, {0.001f, -0.02f}}, 22, kTail);
                        body.frame = {};
                    }
                }
                panel(-0.7f, 0.7f, 0.72f, 0.98f, kPlastic);
                pipe(0.56f, 0.86f, 0.05f, kChrome);
                break;
            case Sport:
                for (const float side : {-1.0f, 1.0f}) panel(side * 0.5f, side * 0.95f, 0.1f, 0.26f, kTail);
                panel(-0.5f, 0.5f, 0.16f, 0.19f, kTail);
                panel(-0.75f, 0.75f, 0.74f, 0.99f, kPlastic);
                for (const float out : {-0.58f, -0.44f, 0.44f, 0.58f}) pipe(out, 0.86f, 0.038f, kChrome);
                break;
            case Muscle:
                panel(-0.94f, 0.94f, 0.08f, 0.38f, kGloss);
                for (const float side : {-1.0f, 1.0f}) for (const float out : {0.46f, 0.64f, 0.82f}) panel(side * (out - 0.07f), side * (out + 0.07f), 0.13f, 0.33f, kTail, kOut * 2.0f);
                panel(-0.97f, 0.97f, 0.5f, 0.66f, kChrome, 0.022f);
                for (const float out : {-0.6f, 0.6f}) pipe(out, 0.95f, 0.042f, kChrome);
                break;
            case Super:
                panel(-0.95f, 0.95f, 0.06f, 0.3f, kGloss);
                panel(-0.93f, 0.93f, 0.13f, 0.18f, kTail, kOut * 2.0f);
                panel(-0.8f, 0.8f, 0.64f, 0.99f, kCarbonDark);
                for (const float out : {-0.16f, 0.16f}) pipe(out, 0.5f, 0.055f, kSteel);
                for (const float out : Steps(-0.66f, 0.66f, 6)) panel(out - 0.008f, out + 0.008f, 0.66f, 1.0f, kCarbonLight, 0.05f);
                break;
            case Race:
                for (const float side : {-1.0f, 1.0f}) panel(side * 0.66f, side * 0.95f, 0.1f, 0.3f, kTail);
                panel(-0.6f, 0.6f, 0.12f, 0.5f, kHole);
                panel(-0.9f, 0.9f, 0.66f, 0.99f, kCarbonDark);
                for (const float out : Steps(-0.75f, 0.75f, 8)) panel(out - 0.008f, out + 0.008f, 0.68f, 1.02f, kCarbonLight, 0.07f);
                pipe(0.0f, 0.58f, 0.05f, kSteel);
                break;
            case Rally:
                for (const float side : {-1.0f, 1.0f}) {
                    panel(side * 0.74f, side * 0.95f, 0.06f, 0.42f, kTail);
                    panel(side * 0.74f, side * 0.95f, 0.43f, 0.5f, kBlink);
                }
                panel(-0.9f, 0.9f, 0.7f, 0.99f, kPlastic);
                pipe(0.5f, 0.84f, 0.05f, kSteel);
                break;
            case Truck:
                for (const float side : {-1.0f, 1.0f}) panel(side * 0.84f, side * 0.97f, 0.06f, 0.5f, kTail);
                panel(-0.98f, 0.98f, 0.66f, 0.86f, kChrome, 0.04f);
                break;
            default:
                panel(-0.95f, 0.95f, 0.12f, 0.24f, kGloss);
                panel(-0.93f, 0.93f, 0.15f, 0.185f, kTail, kOut * 2.0f);
                for (const float side : {-1.0f, 1.0f}) panel(side * 0.66f, side * 0.93f, 0.13f, 0.23f, kTail, kOut * 2.0f);
                panel(-0.7f, 0.7f, 0.76f, 0.98f, kPlastic);
                break;
        }
        const float down = kind == Truck ? 0.76f : kind == Muscle ? 0.8f : kind == Super || kind == Race ? 0.82f : 0.52f;
        const float off = kind == Truck ? 0.05f : kind == Race ? 0.085f : kind == Super ? 0.062f : 0.016f;
        const Vec plate = Behind(middle, down) - Vec{0.0f, 0.0f, off};
        Mark(Frame{plate, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, [&](Painter& paint) {
            paint.Box({-0.16f, -0.045f, 0.32f, 0.09f}, 0.01f, {0.93f, 0.94f, 0.96f, 1.0f});
            paint.depth = -0.0015f;
            paint.Frame({-0.154f, -0.039f, 0.308f, 0.078f}, 0.008f, 0.004f, {0.1f, 0.14f, 0.4f, 1.0f});
            paint.Text({-0.15f, -0.036f, 0.3f, 0.072f}, "BloodedVR", 0.062f, {0.08f, 0.1f, 0.3f, 1.0f});
        });
    }

    void Coach::Trims() {
        const Finish line{{0.02f, 0.02f, 0.024f, 1.0f}, 0.0f, 1.0f};
        for (const float side : {-1.0f, 1.0f}) {
            const auto skin_ = [&](float y, float z, float out) { return Vec{middle + side * (Side(y, z) + out), y, z}; };
            const float front = std::min(room.cowl - 0.04f, lines.front - arch - 0.05f);
            const float back = std::max(-0.44f, lines.rear + arch + 0.05f);
            for (const auto& [z, lean] : {std::pair{front, -0.02f}, std::pair{back, 0.05f}}) {
                Clay::Row seam;
                for (const float up : Steps(0.1f, 1.0f, 8)) {
                    const float y = sill + (Shoulder(z) - sill) * up;
                    seam.push_back(skin_(y, z + lean * (1.0f - up), 0.0005f));
                }
                body.frame = {};
                body.Tube(seam, 0.0035f, 6, line);
            }
            const float y = room.belt - 0.085f;
            const Vec grip = skin_(y, back + 0.14f, 0.012f);
            body.Block(grip, {0.011f, 0.011f, 0.06f}, 0.008f, kind == Muscle || kind == Truck ? kChrome : kind == Race ? kPlastic : skin.paint);
            if (kind == Super || kind == Race) {
                Patch(8, 6, kHole, [&](float along, float down) {
                    const float z = lines.rear + arch + 0.05f + (0.3f - 0.12f * down) * along;
                    return skin_(room.belt - 0.09f - 0.24f * down, z, 0.005f);
                });
            }
            if (kind == Sport || kind == Race) {
                Patch(5, 5, kHole, [&](float along, float down) { return skin_(room.belt - 0.1f - 0.13f * down, lines.front - arch - 0.06f - 0.11f * along - 0.03f * down, 0.005f); });
            }
            if (kind == Rally) {
                for (const float axle : {lines.front, lines.rear}) {
                    body.Block({middle + side * (wide - 0.1f), ground + 0.19f, axle - arch - 0.02f}, {0.12f, 0.12f, 0.006f}, 0.004f, {{0.85f, 0.1f, 0.08f, 1.0f}, 0.1f, 8.0f});
                }
                Patch(20, 3, {{0.95f, 0.75f, 0.08f, 1.0f}, 0.5f, 12.0f}, [&](float along, float down) {
                    const float z = lines.rear + arch + 0.03f + (lines.front - lines.rear - 2.0f * arch - 0.06f) * along;
                    return skin_(sill + 0.1f + 0.09f * along - 0.07f * down, z, 0.004f);
                });
            }
            if (kind == Tuner) {
                Patch(20, 3, {Canvas::Mix(accent, kWhite, 0.55f), 0.5f, 12.0f}, [&](float along, float down) {
                    const float z = lines.rear + arch + 0.04f + (lines.front - lines.rear - 2.0f * arch - 0.08f) * along;
                    return skin_(sill + 0.17f - 0.05f * (1.0f - along) * down - 0.008f * down, z, 0.004f);
                });
            }
            if (kind == Race) {
                const float z = 0.24f;
                const float at = room.belt - 0.19f;
                const Vec centre = skin_(at, z, 0.014f);
                Mark(Frame{centre, {0, 0, side < 0.0f ? -1.0f : 1.0f}, {0, 1, 0}, {-side, 0, 0}}, [&](Painter& paint) {
                    paint.Disc(0.0f, 0.0f, 0.13f, kWhite);
                    paint.depth = -0.0015f;
                    paint.Text({-0.12f, -0.09f, 0.24f, 0.18f}, "07", 0.16f, kInk);
                });
            }
        }
        if (kind == Muscle) for (const float out : {-0.17f, 0.17f}) Stripe(out, 0.075f, {{0.95f, 0.95f, 0.96f, 1.0f}, 0.5f, 12.0f});
        if (kind == Race) {
            Stripe(-0.14f, 0.05f, {accent, 0.5f, 12.0f});
            Stripe(0.0f, 0.05f, {{0.08f, 0.08f, 0.1f, 1.0f}, 0.5f, 12.0f});
        }
        if (kind == Super || kind == Race) {
            for (const float side : {-1.0f, 1.0f}) {
                for (int i = 0; i < 3; ++i) {
                    Patch(6, 2, kHole, [&](float along, float down) {
                        const float x = middle + side * (0.3f + 0.24f * along);
                        const float z = lines.front - 0.12f - 0.07f * static_cast<float>(i) + 0.03f * down + 0.05f * along;
                        return Vec{x, Top(x, z) + 0.005f, z};
                    });
                }
            }
        }
        if (kind == Race || kind == Super || kind == Tuner) {
            const float y = Bottom(lines.nose) - 0.012f;
            Patch(24, 2, kind == Tuner ? kPlastic : kCarbonLight, [&](float along, float down) {
                const float x = middle + (along * 2.0f - 1.0f) * (Edge(lines.nose) + 0.02f);
                const Vec at = Ahead(x, 1.0f);
                return Vec{x, y, at.z - 0.1f + (kind == Race ? 0.2f : 0.14f) * down};
            });
        }
    }

    void Coach::Stripe(float centre, float half, const Finish& finish) {
        const auto lane = [&](float from, float to, int rows, const std::function<float(float, float)>& high) {
            Patch(6, rows, finish, [&](float along, float down) {
                const float x = middle + centre + (along * 2.0f - 1.0f) * half;
                const float z = from + (to - from) * down;
                return Vec{x, high(x, z) + 0.004f, z};
            });
        };
        lane(room.cowl + 0.03f, lines.nose, 20, [&](float x, float z) { return Top(x, z); });
        lane(deckAt - 0.01f, lines.tail, 8, [&](float x, float z) { return Top(x, z); });
        const float left = room.left + 0.045f;
        const float right = room.right - 0.045f;
        lane(room.header + 0.03f, -0.68f, 12, [&](float x, float z) {
            const float share = (x - left) / (right - left) * 2.0f - 1.0f;
            return room.roof + 0.052f + 0.034f * (1.0f - share * share) - 0.05f * Soft(0.0f, -0.69f, z) - 0.022f * Soft(room.header - 0.1f, room.header + 0.04f, z);
        });
    }

    void Coach::Spoiler() {
        const Finish blade = kind == Race || kind == Super ? kCarbonLight : skin.paint;
        const auto foil = [&](float half, float y, float z, float deep, float tilt, const Finish& finish) {
            body.frame = Place({middle, y, z}).Pitch(tilt);
            std::vector<Clay::Row> rows;
            for (const float turn : Steps(0.0f, 2.0f, 16)) {
                const float a = turn * kPi;
                Clay::Row row;
                for (const float x : Steps(-half, half, 10)) row.push_back({x, std::sin(a) * deep * 0.11f * (1.0f + 0.5f * std::cos(a)), std::cos(a) * deep * 0.5f});
                rows.push_back(row);
            }
            const Vec heart = body.heart;
            body.heart = {middle, y, z};
            body.Loft(rows, finish);
            body.heart = heart;
            body.frame = {};
        };
        const float deck = Crest(lines.tail);
        if (lines.wing == 1) {
            Patch(20, 3, skin.paint, [&](float along, float down) {
                const float x = middle + (along * 2.0f - 1.0f) * Edge(lines.tail) * 0.94f;
                const float z = lines.tail + 0.16f - 0.17f * down;
                return Vec{x, Top(x, z) + 0.004f + 0.045f * down * down, z};
            });
            Patch(20, 1, skin.paint, [&](float along, float down) {
                const float x = middle + (along * 2.0f - 1.0f) * Edge(lines.tail) * 0.94f;
                return Vec{x, Top(x, lines.tail) + 0.049f * (1.0f - down), lines.tail - 0.01f + 0.008f * down};
            });
        } else if (lines.wing == 2 || lines.wing == 3) {
            const float rise = lines.wing == 3 ? 0.33f : 0.2f;
            const float half = wide * (lines.wing == 3 ? 0.98f : 0.88f);
            const float z = lines.tail + (lines.wing == 3 ? 0.02f : 0.12f);
            foil(half, deck + rise, z, lines.wing == 3 ? 0.27f : 0.2f, 7.0f, blade);
            for (const float side : {-1.0f, 1.0f}) {
                body.Block({middle + side * half * 0.55f, deck + rise * 0.48f, z + 0.03f}, {0.011f, rise * 0.5f, 0.045f}, 0.008f, kPlastic);
                body.Block({middle + side * half, deck + rise - 0.01f, z}, {0.008f, lines.wing == 3 ? 0.085f : 0.05f, lines.wing == 3 ? 0.16f : 0.11f}, 0.006f, lines.wing == 3 ? Finish{accent, 0.5f, 12.0f} : blade);
            }
        } else if (lines.wing == 4) {
            foil(wide * 0.78f, room.roof + 0.12f, -0.8f, 0.24f, -4.0f, skin.paint);
            for (const float side : {-1.0f, 1.0f}) {
                body.Block({middle + side * wide * 0.78f, room.roof + 0.09f, -0.8f}, {0.008f, 0.07f, 0.13f}, 0.006f, {{0.95f, 0.75f, 0.08f, 1.0f}, 0.5f, 12.0f});
                body.Block({middle + side * wide * 0.45f, room.roof + 0.06f, -0.74f}, {0.01f, 0.06f, 0.05f}, 0.006f, kPlastic);
            }
            body.Block({middle + 0.2f, room.roof + 0.115f, 0.12f}, {0.14f, 0.045f, 0.1f}, 0.03f, skin.paint);
            body.Block({middle + 0.2f, room.roof + 0.118f, 0.215f}, {0.11f, 0.03f, 0.008f}, 0.005f, kHole);
        }
    }

    void Coach::Bed() {
        const float floor = room.belt - 0.4f;
        const float from = deckAt - 0.06f;
        const float to = lines.tail + 0.07f;
        const Finish liner{{0.11f, 0.11f, 0.12f, 1.0f}, 0.1f, 10.0f};
        body.frame = {};
        body.Block({middle, floor, (from + to) * 0.5f}, {wide - 0.16f, 0.02f, (from - to) * 0.5f}, 0.01f, liner);
        for (const float side : {-1.0f, 1.0f}) {
            const float x = middle + side * (wide - 0.15f);
            body.Wall({x, floor, from}, {x, floor, to}, {x, room.belt, to}, {x, room.belt, from}, {-side, 0.25f, 0}, liner);
            Patch(1, 12, skin.paint, [&](float along, float down) {
                const float z = deckAt + (lines.tail - deckAt) * down;
                const float edge = middle + side * Edge(z);
                return Vec{edge + (x - edge) * along, Shoulder(z) + (room.belt + 0.006f - Shoulder(z)) * along, z};
            });
            body.Tube({{middle + side * (wide - 0.13f), room.belt + 0.045f, from - 0.03f}, {middle + side * (wide - 0.13f), room.belt + 0.045f, to + 0.05f}}, 0.018f, 10, kChrome);
            for (const float z : {from - 0.05f, (from + to) * 0.5f, to + 0.07f}) body.Rod({middle + side * (wide - 0.13f), room.belt, z}, {middle + side * (wide - 0.13f), room.belt + 0.045f, z}, 0.014f, 0.014f, 8, kChrome);
        }
        body.Wall({middle - wide + 0.15f, floor, from}, {middle + wide - 0.15f, floor, from}, {middle + wide - 0.15f, room.belt, from}, {middle - wide + 0.15f, room.belt, from}, {0, 0.25f, -1}, liner);
        body.Block({middle, (floor + room.belt) * 0.5f, lines.tail + 0.045f}, {wide - 0.1f, (room.belt - floor) * 0.5f, 0.03f}, 0.015f, skin.paint);
        for (const float out : {-0.66f, 0.66f}) {
            body.Rod({middle + out, -0.3f, room.back - 0.48f}, {middle + out, room.roof + 0.28f, room.back - 0.5f}, 0.04f, 0.04f, 14, kChrome);
            body.Rod({middle + out, room.roof + 0.28f, room.back - 0.5f}, {middle + out, room.roof + 0.36f, room.back - 0.56f}, 0.04f, 0.042f, 14, kChrome);
        }
    }
}
