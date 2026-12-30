#include "CabinKit.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace BloodedVR::CarCabin {
    namespace {
        const Profile kSoftTop = {{-0.172f, 1.03f}, {-0.166f, 0.93f}, {-0.167f, 0.82f}, {-0.174f, 0.73f}, {-0.186f, 0.672f}, {-0.203f, 0.644f}, {-0.222f, 0.638f}};
        const Profile kSoftFace = {{-0.22f, 0.644f}, {-0.27f, 0.648f}, {-0.324f, 0.654f}};
        const Profile kSoftKnee = {{-0.32f, 0.64f}, {-0.334f, 0.626f}, {-0.37f, 0.62f}, {-0.43f, 0.628f}, {-0.5f, 0.658f}, {-0.56f, 0.71f}, {-0.6f, 0.79f}};

        std::string Digits(int value) { return std::to_string(value); }
    }

    void Cabin::MakeTuner() {
        Shell();
        Roof();
        Dash({{kSoftTop, skin.dash}, {kSoftFace, skin.trim}, {kSoftKnee, skin.lower}}, 0.045f, 0.022f);
        Tunnel(-0.66f, 0.1f);
        const Frame stack = Place({room.middle, -0.3f, 0.61f}).Yaw(10.0f).Pitch(8.0f);
        body.frame = stack;
        body.Block({0, -0.03f, 0.022f}, {0.118f, 0.13f, 0.03f}, 0.014f, skin.lower);
        body.Block({0, 0.0f, 0.004f}, {0.1f, 0.058f, 0.015f}, 0.008f, kPlastic);
        Mark(stack.Move({0, 0, -0.0118f}), [&](Painter& paint) {
            paint.Box({-0.092f, -0.05f, 0.184f, 0.1f}, 0.006f, {0.03f, 0.035f, 0.05f, 1.0f});
            paint.depth = -0.0006f;
            paint.Text({-0.085f, 0.022f, 0.09f, 0.018f}, "BloodedVR FM", 0.013f, kGrey, Align::Left);
            paint.Text({-0.085f, -0.008f, 0.1f, 0.03f}, "99.9", 0.03f, kWhite, Align::Left);
            for (int i = 0; i < 14; ++i) paint.Box({-0.084f + 0.0122f * static_cast<float>(i), -0.044f, 0.0088f, 0.008f + 0.022f * std::fabs(std::sin(static_cast<float>(i) * 1.7f + 0.6f))}, 0.001f, Canvas::Mix(accent, kWhite, 0.15f));
            for (const float x : {0.03f, 0.055f, 0.08f}) paint.Disc(x, 0.03f, 0.007f, Canvas::Mix(accent, kInk, 0.4f));
        });
        for (const float x : {-0.07f, 0.0f, 0.07f}) Knob(stack.Move({0, -0.1f, -0.01f}), x, 0.0f, 0.019f, kSteel);
        Button(stack.Move({0, -0.066f, -0.01f}), 0.0f, 0.0f, 0.026f, 0.011f, {kRed, 0.3f, 12.0f});
        for (const float x : {room.left + 0.09f, 0.2f, 0.52f, room.right - 0.1f}) RoundVent(Place({x, -0.258f, 0.632f}).Yaw(x < 0.0f ? -14.0f : 12.0f).Pitch(6.0f), 0.033f, skin.metal);
        Mark(Place({0.8f, -0.268f, 0.634f}).Yaw(16.0f), [&](Painter& paint) { paint.Text({-0.1f, -0.02f, 0.2f, 0.04f}, "BloodedVR", 0.034f, Canvas::Mix(accent, kWhite, 0.4f)); });
        for (int i = 0; i < 2; ++i) {
            const float up = static_cast<float>(i);
            const Frame pod = Place({room.left + 0.045f + 0.014f * up, -0.108f + 0.082f * up, 0.84f - 0.12f * up}).Yaw(-27.0f).Pitch(5.0f);
            body.frame = pod;
            body.Spin({}, {{0.036f, -0.008f}, {0.042f, 0.0f}, {0.04f, 0.03f}, {0.02f, 0.055f}, {0.001f, 0.06f}}, 22, kPlastic);
            Gauge(pod.Move({0, 0, -0.006f}), 0.029f, kPlastic, i == 0 ? 0.34f : 0.55f, i == 0 ? "BOOST" : "OIL");
        }
        stick.frame = Place(stickAt);
        stick.Rod({0, 0, 0}, {0, 0.13f, 0}, 0.008f, 0.0065f, 10, kChrome);
        stick.Block({0, 0.15f, 0}, {0.026f, 0.026f, 0.026f}, 0.026f, {Canvas::Mix(accent, kWhite, 0.08f), 0.6f, 12.0f});
        Boot({stickAt.x, stickAt.y - 0.03f, stickAt.z}, skin.seat);
        body.frame = {};
        body.Rod({room.middle + 0.07f, -0.63f, 0.12f}, {room.middle + 0.07f, -0.56f, 0.27f}, 0.013f, 0.012f, 10, skin.seat);
        body.Rod({room.middle + 0.07f, -0.56f, 0.27f}, {room.middle + 0.07f, -0.555f, 0.281f}, 0.0075f, 0.0075f, 8, {kRed, 0.4f, 12.0f});
        const Vec hang{room.middle - 0.02f, room.roof - 0.13f, room.header + 0.055f};
        for (const float side : {-1.0f, 1.0f}) {
            const Vec dice = hang + Vec{side * 0.024f, side < 0.0f ? -0.1f : -0.078f, 0.0f};
            body.frame = {};
            body.Rod(hang, dice, 0.0012f, 0.0012f, 5, kRubber);
            const Frame cube = Place(dice + Vec{0, -0.02f, 0}).Yaw(side * 24.0f + 20.0f).Roll(side * 7.0f);
            body.frame = cube;
            body.Block({}, {0.02f, 0.02f, 0.02f}, 0.006f, {{0.86f, 0.86f, 0.88f, 1.0f}, 0.1f, 8.0f});
            const Frame sides[] = {cube.Move({0, 0, -0.0208f}), Frame{cube.At({-0.0208f, 0, 0}), cube.z * -1.0f, cube.y, cube.x}, Frame{cube.At({0.0208f, 0, 0}), cube.z, cube.y, cube.x * -1.0f}};
            for (int face = 0; face < 3; ++face) {
                Mark(sides[face], [&](Painter& paint) {
                    for (const float spot : {-0.0085f, 0.0085f}) {
                        paint.Disc(spot, spot, 0.0034f, kInk);
                        if (face > 0) paint.Disc(spot, -spot, 0.0034f, kInk);
                    }
                    if (face != 1) paint.Disc(0.0f, 0.0f, 0.0034f, kInk);
                });
            }
        }
        body.frame = {};
        Seat(0.0f, false);
        Seat(room.mate, false);
        Mirror();
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeSport() {
        Shell();
        Roof();
        Dash({{kSoftTop, skin.dash}, {kSoftFace, skin.trim}, {kSoftKnee, skin.lower}}, 0.045f, 0.022f);
        Tunnel(-0.64f, 0.105f);
        const Frame stack = Place({room.middle, -0.33f, 0.6f}).Yaw(8.0f).Pitch(12.0f);
        body.frame = stack;
        body.Block({0, -0.05f, 0.02f}, {0.1f, 0.15f, 0.028f}, 0.012f, skin.trim);
        body.Block({0, 0.035f, -0.004f}, {0.082f, 0.04f, 0.006f}, 0.004f, kPlastic);
        Mark(stack.Move({0, 0.035f, -0.0108f}), [&](Painter& paint) {
            paint.Box({-0.076f, -0.034f, 0.152f, 0.068f}, 0.004f, {0.05f, 0.04f, 0.03f, 1.0f});
            paint.depth = -0.0006f;
            paint.Text({-0.07f, 0.002f, 0.14f, 0.026f}, "10:24", 0.026f, kAmber);
            paint.Text({-0.07f, -0.026f, 0.14f, 0.016f}, "21 C     BloodedVR FM", 0.011f, kAmber);
        });
        for (int row = 0; row < 2; ++row) for (int i = 0; i < 5; ++i) Button(stack.Move({0, 0, -0.01f}), -0.06f + 0.03f * static_cast<float>(i), -0.03f - 0.02f * static_cast<float>(row), 0.024f, 0.012f, kPlastic, 0.003f);
        for (const float x : {-0.055f, 0.055f}) Knob(stack.Move({0, -0.105f, -0.01f}), x, 0.0f, 0.021f, kSteel);
        Button(stack.Move({0, -0.105f, -0.01f}), 0.0f, 0.0f, 0.03f, 0.03f, {kRed, 0.4f, 12.0f}, 0.006f);
        Mark(stack.Move({0, -0.105f, -0.0168f}), [&](Painter& paint) { paint.Text({-0.015f, -0.007f, 0.03f, 0.014f}, "START", 0.0075f, kWhite); });
        for (int i = 0; i < 3; ++i) {
            const float x = room.middle + 0.088f * static_cast<float>(i - 1);
            const Frame pod = Place({x, -0.146f, 0.7f}).Yaw(17.0f).Pitch(10.0f);
            body.frame = pod;
            body.Spin({}, {{0.037f, -0.012f}, {0.043f, -0.004f}, {0.043f, 0.05f}, {0.03f, 0.085f}, {0.001f, 0.095f}}, 24, skin.dash);
            Gauge(pod.Move({0, 0, -0.008f}), 0.03f, skin.metal, 0.3f + 0.16f * static_cast<float>(i), i == 0 ? "OIL" : i == 1 ? "VOLT" : "TEMP", {0.93f, 0.91f, 0.85f, 1.0f}, kInk);
        }
        for (const float x : {room.left + 0.09f, 0.62f, room.right - 0.1f}) RoundVent(Place({x, -0.26f, 0.63f}).Yaw(x < 0.0f ? -14.0f : 12.0f).Pitch(6.0f), 0.036f, skin.metal);
        body.frame = {};
        body.Tube({{0.5f, -0.223f, 0.632f}, {room.right - 0.02f, -0.223f, 0.6f}}, 0.003f, 6, skin.thread);
        body.Tube({{room.left + 0.02f, -0.223f, 0.602f}, {-0.2f, -0.223f, 0.632f}}, 0.003f, 6, skin.thread);
        Mark(Place({0.84f, -0.275f, 0.63f}).Yaw(16.0f), [&](Painter& paint) { paint.Text({-0.1f, -0.016f, 0.2f, 0.032f}, "BloodedVR GT", 0.024f, kInk); });
        stick.frame = Place(stickAt);
        stick.Rod({0, 0, 0}, {0, 0.1f, 0}, 0.009f, 0.0075f, 10, kChrome);
        stick.Block({0, 0.125f, 0}, {0.022f, 0.032f, 0.022f}, 0.02f, skin.metal);
        stick.Block({0, 0.152f, 0}, {0.016f, 0.007f, 0.016f}, 0.007f, skin.lower);
        Boot({stickAt.x, stickAt.y - 0.02f, stickAt.z}, skin.lower);
        Seat(0.0f, false);
        Seat(room.mate, false);
        Mirror();
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeMuscle() {
        Shell();
        Roof();
        Dash({{{{-0.172f, 1.03f}, {-0.167f, 0.88f}, {-0.169f, 0.72f}, {-0.172f, 0.66f}}, skin.dash}, {{{-0.171f, 0.66f}, {-0.176f, 0.638f}, {-0.19f, 0.63f}, {-0.205f, 0.634f}, {-0.212f, 0.648f}}, skin.dash},
              {{{-0.21f, 0.65f}, {-0.3f, 0.654f}, {-0.396f, 0.66f}}, skin.trim}, {{{-0.394f, 0.654f}, {-0.402f, 0.636f}, {-0.418f, 0.634f}, {-0.43f, 0.65f}, {-0.47f, 0.78f}}, skin.dash}}, 0.02f, 0.016f);
        body.frame = {};
        for (const float y : {-0.214f, -0.392f}) body.Tube({{room.left + 0.03f, y, 0.622f}, {-0.3f, y, 0.646f}, {0.9f, y, 0.646f}, {room.right - 0.03f, y, 0.622f}}, 0.0042f, 8, kChrome);
        for (int i = 0; i < 9; ++i) {
            const float y = -0.228f - 0.0185f * static_cast<float>(i);
            const float x = std::sin(static_cast<float>(i) * 2.3f) * 0.05f;
            body.Tube({{room.left + 0.06f, y, 0.6385f}, {-0.12f + x, y - 0.004f, 0.6505f}, {0.4f - x, y + 0.004f, 0.6508f}, {room.right - 0.07f, y, 0.637f}}, 0.0013f, 4, {{0.2f, 0.085f, 0.035f, 1.0f}, 0.1f, 8.0f});
        }
        Tunnel(-0.7f, 0.085f);
        for (const auto& [x, share, name] : {std::tuple{-0.27f, 0.62f, "FUEL"}, std::tuple{-0.38f, 0.4f, "TEMP"}, std::tuple{0.2f, 0.5f, "OIL"}, std::tuple{0.305f, 0.55f, "AMPS"}})
            Gauge(Place({x, -0.3f, 0.638f}).Yaw(x < 0.0f ? -16.0f : 14.0f).Pitch(8.0f), 0.04f, kChrome, share, name, {0.9f, 0.87f, 0.78f, 1.0f}, kInk);
        const Frame radio = Place({0.47f, -0.3f, 0.638f}).Yaw(15.0f).Pitch(7.0f);
        body.frame = radio;
        body.Block({0, 0, 0.004f}, {0.098f, 0.036f, 0.012f}, 0.005f, kChrome);
        for (const float x : {-0.078f, 0.078f}) Knob(radio.Move({0, 0, -0.008f}), x, 0.0f, 0.015f, kPlastic);
        Mark(radio.Move({0, 0, -0.0088f}), [&](Painter& paint) {
            paint.Box({-0.056f, -0.006f, 0.112f, 0.034f}, 0.003f, {0.1f, 0.07f, 0.03f, 1.0f});
            paint.depth = -0.0006f;
            paint.Text({-0.054f, 0.011f, 0.108f, 0.012f}, "55  70  90  120  160", 0.0095f, kAmber);
            paint.Line(-0.05f, 0.004f, 0.05f, 0.004f, 0.0012f, kAmber);
            paint.Line(0.016f, -0.003f, 0.016f, 0.01f, 0.0018f, kRed);
        });
        for (int i = 0; i < 5; ++i) Button(radio.Move({0, -0.02f, -0.009f}), -0.046f + 0.023f * static_cast<float>(i), 0.0f, 0.019f, 0.01f, kChrome, 0.004f);
        const Frame box = Place({0.82f, -0.3f, 0.644f}).Yaw(4.0f);
        body.frame = box;
        body.Block({0, 0, 0.004f}, {0.16f, 0.062f, 0.008f}, 0.005f, skin.trim);
        body.Block({0, 0.035f, -0.006f}, {0.012f, 0.008f, 0.006f}, 0.004f, kChrome);
        Mark(box.Move({0, -0.012f, -0.0048f}), [&](Painter& paint) { paint.Text({-0.14f, -0.024f, 0.28f, 0.048f}, "BloodedVR 500", 0.045f, {0.85f, 0.86f, 0.9f, 1.0f}); });
        stick.frame = Place(stickAt);
        stick.Rod({0, -0.02f, 0}, {0, 0.17f, 0.0f}, 0.009f, 0.008f, 10, kChrome);
        stick.Block({0, 0.2f, 0.0f}, {0.02f, 0.02f, 0.02f}, 0.016f, kChrome);
        stick.Rod({-0.012f, 0.202f, -0.004f}, {0.058f, 0.196f, -0.012f}, 0.018f, 0.015f, 12, {{0.42f, 0.2f, 0.085f, 1.0f}, 0.5f, 14.0f});
        stick.Block({0.062f, 0.195f, -0.012f}, {0.008f, 0.017f, 0.017f}, 0.008f, kChrome);
        Boot({stickAt.x, stickAt.y - 0.06f, stickAt.z}, kRubber);
        Hood(0.12f, 0.036f);
        const float middle = (room.left + room.right) * 0.5f;
        for (const float side : {-1.0f, 1.0f}) {
            Clay::Row left;
            Clay::Row right;
            for (const float z : Steps(1.3f, 2.1f, 8)) {
                const float y = room.dash - 0.031f - 0.12f * Soft(1.1f, 2.4f, z) + 0.036f * Soft(1.22f, 1.3f, z) * Soft(2.0f, 1.6f, z);
                left.push_back({middle + side * 0.075f - 0.035f, y, z});
                right.push_back({middle + side * 0.075f + 0.035f, y, z});
            }
            body.frame = {};
            body.Loft({left, right}, {kWhite, 0.4f, 16.0f});
        }
        body.Block({middle, room.dash - 0.024f, 1.245f}, {0.14f, 0.015f, 0.01f}, 0.006f, kHole);
        Seat(0.0f, false);
        Seat(room.mate, false);
        for (const float x : {0.0f, room.mate}) {
            body.frame = Back(x);
            for (int i = -3; i <= 3; ++i) body.Tube({{0.032f * static_cast<float>(i), 0.03f, 0.066f}, {0.032f * static_cast<float>(i), 0.49f, 0.066f}}, 0.0042f, 6, skin.seat);
        }
        body.frame = {};
        Mirror();
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeSuper() {
        Shell();
        Roof();
        Dash({{{{-0.17f, 1.03f}, {-0.18f, 0.76f}}, skin.dash}, {{{-0.18f, 0.76f}, {-0.232f, 0.636f}}, skin.lower}, {{{-0.232f, 0.636f}, {-0.24f, 0.632f}}, skin.trim}, {{{-0.24f, 0.632f}, {-0.335f, 0.69f}}, skin.dash},
              {{{-0.335f, 0.69f}, {-0.362f, 0.612f}}, skin.lower}, {{{-0.362f, 0.612f}, {-0.48f, 0.655f}}, skin.dash}, {{{-0.48f, 0.655f}, {-0.6f, 0.82f}}, skin.lower}}, 0.06f, 0.024f);
        const float low = -fit.floor;
        const float x = room.middle;
        const std::vector<float> across = {-0.13f, -0.105f, 0.105f, 0.13f};
        const std::vector<std::array<float, 2>> spine = {{-0.27f, 0.628f}, {-0.41f, 0.56f}, {-0.56f, 0.44f}, {-0.62f, 0.34f}, {-0.63f, 0.05f}, {-0.6f, -0.1f}, {-0.58f, -0.4f}};
        for (std::size_t i = 0; i + 1 < spine.size(); ++i) {
            const auto row = [&](const std::array<float, 2>& at) {
                Clay::Row line;
                for (const float side : across) line.push_back({x + side, at[0] - (std::fabs(side) > 0.12f ? 0.025f : 0.0f), at[1]});
                return line;
            };
            body.frame = {};
            body.Loft({row(spine[i]), row(spine[i + 1])}, i % 2 == 0 ? skin.lower : skin.dash);
            for (const float side : {-0.13f, 0.13f}) {
                body.Wall({x + side, spine[i][0] - 0.025f, spine[i][1]}, {x + side, spine[i + 1][0] - 0.025f, spine[i + 1][1]}, {x + side, low, spine[i + 1][1] + 0.02f}, {x + side, low, spine[i][1] + 0.02f}, {side, 0.0f, -0.05f}, skin.lower);
                body.Tube({{x + side * 0.82f, spine[i][0] + 0.001f, spine[i][1]}, {x + side * 0.82f, spine[i + 1][0] + 0.001f, spine[i + 1][1]}}, 0.0028f, 6, skin.trim);
            }
        }
        const Frame screen = Place({x, -0.337f, 0.586f}).Pitch(26.0f);
        body.frame = screen;
        body.Block({0, 0, 0}, {0.078f, 0.055f, 0.007f}, 0.005f, kPlastic);
        Mark(screen.Move({0, 0, -0.0078f}), [&](Painter& paint) {
            paint.Box({-0.072f, -0.049f, 0.144f, 0.098f}, 0.004f, {0.02f, 0.02f, 0.03f, 1.0f});
            paint.depth = -0.0006f;
            for (int i = 0; i < 6; ++i) paint.Shape({{-0.062f + 0.021f * static_cast<float>(i), 0.012f}, {-0.046f + 0.021f * static_cast<float>(i), 0.012f}, {-0.042f + 0.021f * static_cast<float>(i), 0.028f}, {-0.058f + 0.021f * static_cast<float>(i), 0.028f}}, i < 4 ? skin.trim.base : kInk);
            paint.Text({-0.065f, -0.02f, 0.13f, 0.024f}, "CORSA", 0.024f, kWhite);
            paint.Text({-0.065f, -0.042f, 0.13f, 0.014f}, "STRADA   SPORT   CORSA", 0.0085f, kGrey);
        });
        const Frame vents = Place({x, -0.222f, 0.634f}).Pitch(14.0f);
        for (const float side : {-0.1f, 0.0f, 0.1f}) HexVent(vents.Move({side, 0.0f, -0.008f}), 0.036f, skin.trim);
        HexVent(Place({room.left + 0.09f, -0.278f, 0.63f}).Yaw(-16.0f), 0.036f, skin.trim);
        HexVent(Place({room.right - 0.1f, -0.278f, 0.63f}).Yaw(14.0f), 0.036f, skin.trim);
        const Frame panel = Place({x, -0.483f, 0.499f}).Pitch(38.7f);
        for (int i = 0; i < 6; ++i) Toggle(panel.Move({0, 0, -0.002f}), -0.07f + 0.028f * static_cast<float>(i), 0.03f, i % 2 == 0, i == 5 ? kRed : kWhite);
        body.frame = panel;
        for (int i = 0; i < 7; ++i) body.Tube({{-0.084f + 0.028f * static_cast<float>(i), 0.014f, -0.001f}, {-0.084f + 0.028f * static_cast<float>(i), 0.026f, -0.018f}, {-0.084f + 0.028f * static_cast<float>(i), 0.046f, -0.018f}, {-0.084f + 0.028f * static_cast<float>(i), 0.054f, -0.001f}}, 0.002f, 5, kSteel);
        body.Spin({0, -0.04f, 0}, {{0.001f, -0.008f}, {0.022f, -0.008f}, {0.026f, -0.002f}, {0.027f, 0.004f}}, 6, {kRed, 0.5f, 12.0f});
        body.frame = panel.Move({0, -0.012f, -0.004f}).Pitch(58.0f);
        body.Block({0, 0.026f, 0}, {0.032f, 0.027f, 0.003f}, 0.002f, {kRed, 0.4f, 12.0f});
        Mark(panel.Move({0, -0.04f, -0.0088f}), [&](Painter& paint) { paint.Text({-0.022f, -0.006f, 0.044f, 0.012f}, "START", 0.0095f, kWhite); });
        stickAt = {x, -0.62f, 0.2f};
        const Frame keys = Frame{{x, -0.6235f, 0.2f}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
        for (int i = 0; i < 3; ++i) {
            Button(keys, -0.055f + 0.055f * static_cast<float>(i), 0.02f, 0.044f, 0.03f, i == 1 ? skin.trim : kPlastic, 0.006f);
            Mark(keys.Move({-0.055f + 0.055f * static_cast<float>(i), 0.02f, -0.0068f}), [&](Painter& paint) { paint.Text({-0.02f, -0.01f, 0.04f, 0.02f}, i == 0 ? "R" : i == 1 ? "N" : "1", 0.018f, kWhite); });
        }
        Carbon(Frame{{x, -0.6235f, 0.1f}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}}, 0.19f, 0.08f);
        Carbon(Place({0.82f, -0.288f, 0.6585f}).Pitch(-31.0f), 0.36f, 0.09f);
        Seat(0.0f, true);
        Seat(room.mate, true);
        Mirror();
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeRace() {
        Shell();
        Roof();
        Dash({{{{-0.172f, 1.03f}, {-0.17f, 0.86f}, {-0.176f, 0.7f}, {-0.19f, 0.664f}}, kPlastic}}, 0.03f, 0.018f);
        const float wide = 0.62f;
        Carbon(Place({0.32f, -0.285f, 0.655f}), wide, 0.19f);
        Carbon(Place({-0.27f, -0.285f, 0.65f}).Yaw(-8.0f), 0.36f, 0.19f);
        body.frame = {};
        body.Tube({{-0.45f, -0.382f, 0.62f}, {-0.1f, -0.382f, 0.648f}, {0.63f, -0.382f, 0.652f}, {0.63f, -0.192f, 0.652f}}, 0.006f, 8, kSteel);
        Cage({{0.72f, 0.73f, 0.76f, 1.0f}, 0.25f, 12.0f});
        const Frame panel = Place({0.35f, -0.3f, 0.6f}).Yaw(14.0f).Pitch(14.0f);
        Carbon(panel, 0.26f, 0.2f);
        body.frame = panel;
        body.Block({0, 0, 0.012f}, {0.134f, 0.104f, 0.01f}, 0.006f, kPlastic);
        const Colour tips[] = {kRed, kAmber, kGreen, kBlue, kWhite, kWhite};
        const char* names[] = {"MAIN", "IGN", "FUEL", "PUMP", "FAN", "RAIN"};
        for (int i = 0; i < 6; ++i) {
            const float x = -0.1f + 0.04f * static_cast<float>(i);
            Toggle(panel.Move({0, 0, -0.003f}), x, 0.06f, i != 5, tips[i]);
            Mark(panel.Move({x, 0.034f, -0.0012f}), [&](Painter& paint) { paint.Text({-0.019f, -0.006f, 0.038f, 0.012f}, names[i], 0.0085f, kWhite); });
        }
        for (int i = 0; i < 3; ++i) Knob(panel.Move({0, 0, -0.002f}), -0.08f + 0.055f * static_cast<float>(i), -0.005f, 0.016f, i == 0 ? Finish{kRed, 0.3f, 12.0f} : i == 1 ? Finish{kBlue, 0.3f, 12.0f} : kSteel);
        for (int i = 0; i < 4; ++i) {
            Button(panel.Move({0, 0, -0.002f}), -0.09f + 0.04f * static_cast<float>(i), -0.055f, 0.026f, 0.026f, {tips[(i + 1) % 4], 0.35f, 12.0f}, 0.006f);
        }
        body.frame = panel.Move({0.092f, -0.03f, 0});
        body.Spin({}, {{0.001f, -0.012f}, {0.02f, -0.012f}, {0.024f, -0.004f}, {0.025f, 0.002f}}, 18, {kRed, 0.4f, 12.0f});
        Mark(panel.Move({0.092f, -0.03f, -0.0132f}), [&](Painter& paint) { paint.Text({-0.02f, -0.007f, 0.04f, 0.014f}, "STOP", 0.0125f, kWhite); });
        const Frame lights = Place({0.0f, -0.148f, 0.66f}).Pitch(10.0f);
        body.frame = lights;
        body.Block({0, 0, 0.008f}, {0.09f, 0.013f, 0.012f}, 0.005f, kPlastic);
        Mark(lights.Move({0, 0, -0.0048f}), [&](Painter& paint) { for (int i = 0; i < 9; ++i) paint.Disc(-0.072f + 0.018f * static_cast<float>(i), 0.0f, 0.0058f, i < 4 ? kGreen : i < 7 ? Colour{0.35f, 0.25f, 0.05f, 1.0f} : Colour{0.3f, 0.05f, 0.05f, 1.0f}); });
        body.frame = {};
        stick.frame = Place(stickAt);
        stick.Rod({0, -0.2f, 0}, {0, 0.1f, 0}, 0.012f, 0.009f, 10, kSteel);
        stick.Block({0, 0.125f, 0}, {0.02f, 0.034f, 0.02f}, 0.018f, {{0.05f, 0.05f, 0.055f, 1.0f}, 0.4f, 12.0f});
        body.Block({stickAt.x, -0.8f, stickAt.z}, {0.06f, 0.06f, 0.12f}, 0.01f, kSteel);
        body.frame = {{room.mate - 0.05f, -fit.floor + 0.1f, 0.2f}, {0, 0, 1}, {0, 1, 0}, {1, 0, 0}};
        body.frame = body.frame.Yaw(90.0f);
        body.Spin({}, {{0.001f, -0.2f}, {0.02f, -0.2f}, {0.024f, -0.17f}, {0.055f, -0.14f}, {0.06f, -0.11f}, {0.06f, 0.16f}, {0.05f, 0.18f}, {0.001f, 0.18f}}, 20, {kRed, 0.6f, 14.0f});
        for (const float z : {-0.07f, 0.1f}) body.Torus({0, 0, z}, 0.062f, 0.006f, 0.0f, 2.0f * kPi, 20, 6, kChrome);
        body.frame = {};
        const Frame box = Place({room.mate + 0.05f, -fit.floor + 0.14f, 0.52f}).Pitch(24.0f);
        body.frame = box;
        body.Block({0, 0, 0.05f}, {0.14f, 0.09f, 0.05f}, 0.008f, kPlastic);
        Mark(box.Move({0, 0, -0.0008f}), [&](Painter& paint) {
            paint.Text({-0.12f, 0.02f, 0.24f, 0.04f}, "BloodedVR RACING", 0.03f, kWhite);
            for (int i = 0; i < 4; ++i) paint.Disc(-0.075f + 0.05f * static_cast<float>(i), -0.03f, 0.008f, i == 1 ? kGreen : kAmber);
        });
        Seat(0.0f, true);
        Belt(0.0f);
        Mirror();
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeRally() {
        Shell();
        Roof();
        Dash({{kSoftTop, skin.dash}, {kSoftFace, skin.dash}, {kSoftKnee, skin.lower}}, 0.045f, 0.024f);
        Cage({{0.86f, 0.87f, 0.9f, 1.0f}, 0.2f, 12.0f});
        const Frame panel = Place({0.36f, -0.292f, 0.585f}).Yaw(10.0f).Pitch(10.0f);
        body.frame = panel;
        body.Block({0, 0, 0.018f}, {0.125f, 0.095f, 0.02f}, 0.006f, kSteel);
        body.Block({0, 0.045f, -0.004f}, {0.11f, 0.036f, 0.006f}, 0.004f, kPlastic);
        Mark(panel.Move({0, 0.045f, -0.0108f}), [&](Painter& paint) {
            paint.Box({-0.104f, -0.03f, 0.208f, 0.06f}, 0.003f, {0.02f, 0.05f, 0.03f, 1.0f});
            paint.depth = -0.0006f;
            paint.Text({-0.1f, 0.0f, 0.1f, 0.028f}, "012.47", 0.027f, kGreen);
            paint.Text({0.0f, 0.0f, 0.1f, 0.028f}, "03:58", 0.027f, kAmber);
            paint.Text({-0.1f, -0.026f, 0.1f, 0.014f}, "KM STAGE 7", 0.01f, kGrey);
            paint.Text({0.0f, -0.026f, 0.1f, 0.014f}, "TIME", 0.01f, kGrey);
        });
        const Colour tips[] = {kRed, kAmber, kWhite, kWhite, kBlue, kGreen};
        for (int i = 0; i < 6; ++i) Toggle(panel.Move({0, 0, -0.003f}), -0.095f + 0.038f * static_cast<float>(i), -0.025f, i % 3 != 2, tips[i]);
        for (int i = 0; i < 4; ++i) Button(panel.Move({0, 0, -0.003f}), -0.085f + 0.05f * static_cast<float>(i), -0.066f, 0.03f, 0.024f, {tips[(i * 2 + 1) % 6], 0.35f, 12.0f}, 0.006f);
        for (const float x : {room.left + 0.09f, 0.6f, room.right - 0.1f}) RoundVent(Place({x, -0.262f, 0.632f}).Yaw(x < 0.0f ? -14.0f : 12.0f).Pitch(6.0f), 0.034f, skin.trim);
        Mark(Place({0.83f, -0.28f, 0.632f}).Yaw(14.0f), [&](Painter& paint) { paint.Text({-0.11f, -0.02f, 0.22f, 0.04f}, "BloodedVR WRC", 0.03f, skin.trim.base); });
        stick.frame = Place(stickAt);
        stick.Rod({0, -0.2f, 0}, {0, 0.13f, 0}, 0.012f, 0.01f, 10, kSteel);
        stick.Block({0, 0.16f, 0}, {0.021f, 0.036f, 0.021f}, 0.019f, skin.trim);
        body.frame = {};
        body.Block({stickAt.x, -0.8f, stickAt.z}, {0.06f, 0.06f, 0.12f}, 0.01f, kSteel);
        body.Rod({stickAt.x + 0.1f, -0.84f, 0.3f}, {stickAt.x + 0.09f, -0.38f, 0.42f}, 0.016f, 0.014f, 10, {kRed, 0.4f, 12.0f});
        body.Rod({stickAt.x + 0.09f, -0.38f, 0.42f}, {stickAt.x + 0.088f, -0.27f, 0.445f}, 0.02f, 0.02f, 12, kRubber);
        Seat(0.0f, true);
        Belt(0.0f);
        Seat(room.mate, true);
        Belt(room.mate);
        const Frame notes = Frame{{room.mate, -0.55f, 0.16f}, {1, 0, 0}, {0, 0.35f, 0.937f}, {0, -0.937f, 0.35f}};
        body.frame = notes;
        body.Block({0, 0, 0.008f}, {0.085f, 0.115f, 0.006f}, 0.004f, skin.trim);
        Mark(notes.Move({0, 0, 0.0008f}), [&](Painter& paint) {
            paint.Box({-0.078f, -0.108f, 0.156f, 0.216f}, 0.004f, {0.92f, 0.91f, 0.86f, 1.0f});
            paint.depth = -0.0006f;
            const char* lines[] = {"L4 > 60", "R3 tightens", "JUMP! 40", "L2 don't cut", "R6 flat out"};
            for (int i = 0; i < 5; ++i) paint.Text({-0.07f, 0.064f - 0.037f * static_cast<float>(i), 0.14f, 0.026f}, lines[i], 0.021f, i == 2 ? kRed : kInk, Align::Left);
        });
        const Frame scoop = Frame{{room.mate * 0.5f, room.roof + 0.018f, 0.12f}, {1, 0, 0}, {0, 0, 1}, {0, 1, 0}};
        SlatVent(scoop, 0.2f, 0.09f, 4, kPlastic);
        body.frame = {};
        Mirror();
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeTruck() {
        Shell();
        Roof();
        Dash({{{{-0.258f, 1.08f}, {-0.25f, 0.92f}, {-0.252f, 0.78f}, {-0.262f, 0.69f}, {-0.282f, 0.668f}}, skin.dash}, {{{-0.28f, 0.676f}, {-0.37f, 0.68f}, {-0.46f, 0.686f}}, skin.trim},
              {{{-0.455f, 0.67f}, {-0.47f, 0.654f}, {-0.5f, 0.648f}, {-0.62f, 0.662f}, {-0.7f, 0.72f}, {-0.74f, 0.82f}}, skin.lower}}, 0.03f, 0.022f);
        body.frame = {};
        body.Tube({{0.5f, -0.262f, 1.06f}, {0.5f, 0.05f, 0.86f}, {0.5f, room.roof, room.header}}, 0.02f, 8, skin.pillar);
        const Frame wing = Place({0.42f, -0.4f, 0.605f}).Yaw(26.0f).Pitch(8.0f);
        body.frame = wing;
        body.Block({0, 0, 0.03f}, {0.17f, 0.15f, 0.035f}, 0.02f, skin.dash);
        body.Block({0, 0.035f, -0.006f}, {0.156f, 0.09f, 0.004f}, 0.003f, skin.trim);
        const char* names[] = {"AIR 1", "AIR 2", "FUEL", "OIL", "TEMP", "VOLT", "AXLE", "TRANS"};
        for (int i = 0; i < 8; ++i) Gauge(wing.Move({-0.116f + 0.077f * static_cast<float>(i % 4), 0.078f - 0.08f * static_cast<float>(i / 4), -0.012f}), 0.028f, kChrome, 0.35f + 0.06f * static_cast<float>(i % 5), names[i]);
        for (int i = 0; i < 8; ++i) Button(wing.Move({0, -0.09f, -0.01f}), -0.126f + 0.036f * static_cast<float>(i), 0.0f, 0.027f, 0.036f, i % 4 == 1 ? Finish{kAmber, 0.3f, 12.0f} : kPlastic, 0.006f);
        SlatVent(Place({room.left + 0.13f, -0.36f, 0.655f}).Yaw(-12.0f), 0.13f, 0.07f, 4, kChrome);
        for (const float x : {0.84f, room.right - 0.14f}) SlatVent(Place({x, -0.36f, 0.66f}).Yaw(10.0f), 0.15f, 0.07f, 4, kChrome);
        Mark(Place({1.1f, -0.36f, 0.677f}), [&](Painter& paint) { paint.Text({-0.09f, -0.02f, 0.18f, 0.04f}, "BloodedVRLINER", 0.028f, {0.9f, 0.86f, 0.7f, 1.0f}); });
        const Frame radio = Place({0.33f, room.roof - 0.09f, room.header - 0.02f}).Yaw(18.0f).Pitch(-16.0f);
        body.frame = radio;
        body.Block({0, 0, 0.045f}, {0.1f, 0.03f, 0.05f}, 0.006f, kPlastic);
        body.Block({0, 0.036f, 0.045f}, {0.11f, 0.004f, 0.03f}, 0.002f, kSteel);
        Mark(radio.Move({0, 0, -0.0058f}), [&](Painter& paint) {
            paint.Box({-0.03f, -0.013f, 0.06f, 0.028f}, 0.003f, {0.08f, 0.02f, 0.02f, 1.0f});
            paint.depth = -0.0006f;
            paint.Text({-0.03f, -0.013f, 0.06f, 0.028f}, "19", 0.026f, kRed);
        });
        for (const float x : {-0.072f, 0.072f}) Knob(radio.Move({0, 0, -0.005f}), x, 0.0f, 0.013f, kChrome);
        Clay::Row cord;
        for (int i = 0; i <= 90; ++i) {
            const float share = static_cast<float>(i) / 90.0f;
            const float turn = share * 18.0f * 2.0f * kPi;
            const Vec at = Between(radio.At({-0.09f, -0.02f, 0.02f}), Vec{0.17f, 0.1f, 0.62f}, share) + Vec{0, -0.12f * share * (1.0f - share) * 4.0f, 0};
            cord.push_back(at + Vec{std::cos(turn) * 0.007f, std::sin(turn) * 0.007f, 0});
        }
        body.frame = {};
        body.Tube(cord, 0.0022f, 5, kRubber);
        body.frame = Place({0.17f, 0.13f, 0.62f}).Yaw(20.0f);
        body.Block({}, {0.024f, 0.036f, 0.016f}, 0.012f, kPlastic);
        for (const float y : {-0.012f, 0.0f, 0.012f}) body.Block({0, y, -0.016f}, {0.014f, 0.0025f, 0.002f}, 0.001f, kSteel);
        body.frame = {};
        body.Rod({-0.3f, room.roof + 0.01f, 0.42f}, {-0.3f, room.roof - 0.14f, 0.42f}, 0.002f, 0.002f, 5, kChrome);
        body.Block({-0.3f, room.roof - 0.15f, 0.42f}, {0.03f, 0.01f, 0.01f}, 0.009f, kChrome);
        stick.frame = Place(stickAt);
        stick.Rod({0, -0.06f, 0}, {-0.03f, 0.3f, -0.04f}, 0.012f, 0.0085f, 10, kChrome);
        stick.Block({-0.032f, 0.33f, -0.042f}, {0.026f, 0.034f, 0.026f}, 0.022f, {{0.07f, 0.07f, 0.075f, 1.0f}, 0.4f, 12.0f});
        stick.Block({-0.032f, 0.325f, -0.069f}, {0.006f, 0.012f, 0.004f}, 0.003f, {kRed, 0.4f, 12.0f});
        Boot({stickAt.x, stickAt.y - 0.04f, stickAt.z}, kRubber);
        body.Block({stickAt.x, -fit.floor + 0.04f, 0.3f}, {0.13f, 0.045f, 0.34f}, 0.03f, skin.lower);
        body.Block({room.middle, -0.66f, -0.08f}, {0.12f, 0.03f, 0.2f}, 0.016f, skin.trim);
        body.frame = {{room.middle, -0.629f, 0.02f}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
        body.Spin({}, {{0.001f, -0.105f}, {0.034f, -0.105f}, {0.039f, -0.1f}, {0.036f, -0.092f}, {0.028f, 0.0f}}, 20, {{0.88f, 0.87f, 0.84f, 1.0f}, 0.2f, 10.0f});
        body.Spin({}, {{0.0355f, -0.07f}, {0.0345f, -0.03f}}, 20, {{0.45f, 0.25f, 0.12f, 1.0f}, 0.05f, 10.0f});
        body.frame = {};
        Seat(0.0f, false);
        Seat(room.mate, false);
        Hood(0.1f, 0.0f);
        body.Block({(room.left + room.right) * 0.5f, room.dash - 0.03f, 1.6f}, {0.012f, 0.05f, 0.05f}, 0.01f, kChrome);
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeElectric() {
        Shell();
        Roof();
        Dash({{{{-0.172f, 1.03f}, {-0.178f, 0.86f}, {-0.19f, 0.72f}, {-0.204f, 0.665f}, {-0.216f, 0.65f}}, skin.dash}, {{{-0.216f, 0.656f}, {-0.234f, 0.662f}}, kHole}, {{{-0.234f, 0.652f}, {-0.26f, 0.65f}, {-0.292f, 0.655f}}, skin.trim},
              {{{-0.292f, 0.65f}, {-0.312f, 0.655f}, {-0.36f, 0.71f}, {-0.46f, 0.88f}}, skin.lower}}, 0.0f, 0.0f);
        const Colour glow = Canvas::Mix(accent, kWhite, 0.35f);
        const auto light = [&](const Clay::Row& path) { marked.Tube(path, 0.0026f, 6, {{std::min(glow[0] * 2.6f, 3.0f), std::min(glow[1] * 2.6f, 3.0f), std::min(glow[2] * 2.6f, 3.0f), 1.0f}, 0.0f, 1.0f}); };
        light({{room.left + 0.03f, -0.297f, 0.608f}, {room.left + 0.12f, -0.297f, 0.644f}, {room.right - 0.12f, -0.297f, 0.644f}, {room.right - 0.03f, -0.297f, 0.608f}});
        light({{room.left + 0.062f, room.belt - 0.1f, 0.6f}, {room.left + 0.062f, room.belt - 0.1f, -0.36f}});
        light({{room.right - 0.062f, room.belt - 0.1f, 0.6f}, {room.right - 0.062f, room.belt - 0.1f, -0.36f}});
        for (int i = 0; i < 26; ++i) {
            const float x = room.left + 0.06f + static_cast<float>(i) * (room.right - room.left - 0.12f) / 25.0f;
            const float side = std::max(Soft(room.left + 0.09f, room.left, x), Soft(room.right - 0.09f, room.right, x));
            body.frame = {};
            body.Block({x, -0.263f, 0.6475f - 0.035f * side}, {0.0009f, 0.026f, 0.0012f}, 0.0005f, {{0.36f, 0.24f, 0.14f, 1.0f}, 0.05f, 8.0f});
        }
        const Frame screen = ScreenPlace();
        body.frame = screen;
        body.Block({0, 0, 0.008f}, {0.187f, 0.117f, 0.008f}, 0.006f, {{0.05f, 0.05f, 0.055f, 1.0f}, 0.5f, 14.0f});
        body.frame = {};
        body.Rod(screen.At({0, -0.02f, 0.012f}), {room.middle, -0.29f, 0.69f}, 0.03f, 0.036f, 12, kPlastic);
        Tunnel(-0.66f, 0.11f);
        const Frame pads = Frame{{room.middle, -0.628f, 0.42f}, {1, 0, 0}, {0, 0.42f, 0.9075f}, {0, -0.9075f, 0.42f}};
        body.frame = pads;
        body.Block({0, 0, 0.012f}, {0.098f, 0.09f, 0.012f}, 0.01f, kRubber);
        for (const float x : {-0.046f, 0.046f}) body.Block({x, 0.0f, -0.002f}, {0.036f, 0.074f, 0.004f}, 0.004f, {{0.02f, 0.02f, 0.025f, 1.0f}, 0.6f, 10.0f});
        body.frame = {};
        body.Rod({0.05f, -0.37f, 0.5f}, {0.21f, -0.335f, 0.49f}, 0.0065f, 0.009f, 10, kPlastic);
        Seat(0.0f, false);
        Seat(room.mate, false);
        Mirror();
        SideMirrors();
        Pedals();
        Guard();
    }

    void Cabin::MakeBike() {
        const Finish paint{Canvas::Mix({0.1f, 0.1f, 0.11f, 1.0f}, accent, 0.72f), 0.8f, 18.0f};
        const Finish dark{{0.06f, 0.06f, 0.068f, 1.0f}, 0.4f, 14.0f};
        const auto tank = [](float z, float turn) {
            const float share = std::clamp((z - 0.04f) / 0.56f, 0.0f, 1.0f);
            const float wide = 0.075f + 0.085f * std::sin(std::min(share * 1.25f, 1.0f) * kPi * 0.5f) - 0.03f * Soft(0.8f, 1.0f, share);
            const float high = 0.055f + 0.07f * Soft(0.0f, 0.55f, share) - 0.02f * Soft(0.75f, 1.0f, share);
            return Vec{std::cos(turn) * wide, -0.7f + std::sin(turn) * high + 0.03f * share, z};
        };
        std::vector<Clay::Row> rows;
        for (const float z : Steps(0.04f, 0.6f, 14)) {
            Clay::Row row;
            for (int i = 0; i <= 18; ++i) row.push_back(tank(z, -0.35f + (kPi + 0.7f) * static_cast<float>(i) / 18.0f));
            rows.push_back(row);
        }
        body.Loft(rows, paint);
        for (const float side : {-1.0f, 1.0f}) {
            std::vector<Clay::Row> stripe(2);
            for (const float z : Steps(0.12f, 0.54f, 9)) {
                for (int k = 0; k < 2; ++k) {
                    Vec at = tank(z, side > 0.0f ? 0.75f + 0.16f * static_cast<float>(k) : kPi - 0.75f - 0.16f * static_cast<float>(k));
                    stripe[static_cast<std::size_t>(k)].push_back(at + Unit({at.x, at.y + 0.7f, 0}) * 0.0016f);
                }
            }
            body.Loft(stripe, {kWhite, 0.4f, 14.0f});
        }
        body.frame = {{0, -0.553f, 0.4f}, {1, 0, 0}, {0, 0.1f, 0.995f}, {0, -0.995f, 0.1f}};
        body.Spin({}, {{0.001f, -0.012f}, {0.03f, -0.012f}, {0.036f, -0.006f}, {0.048f, -0.004f}, {0.05f, 0.012f}}, 24, dark);
        for (int i = 0; i < 6; ++i) body.Spin({std::cos(kPi / 3.0f * static_cast<float>(i)) * 0.042f, std::sin(kPi / 3.0f * static_cast<float>(i)) * 0.042f, -0.005f}, {{0.001f, -0.002f}, {0.0035f, -0.002f}, {0.004f, 0.001f}}, 8, kChrome);
        body.frame = Place({0, -0.76f, -0.16f}).Pitch(-5.0f);
        body.Block({0, 0, 0}, {0.12f, 0.035f, 0.21f}, 0.03f, kRubber);
        body.Block({0, 0.05f, -0.26f}, {0.1f, 0.04f, 0.1f}, 0.03f, paint);
        body.frame = {};
        for (const float side : {-1.0f, 1.0f}) {
            const Clay::Row spar = Curve({{side * 0.12f, -0.6f, 0.66f}, {side * 0.16f, -0.74f, 0.5f}, {side * 0.15f, -0.86f, 0.24f}, {side * 0.11f, -0.98f, 0.0f}}, 5);
            body.Tube(spar, 0.026f, 10, kSteel);
            body.Tube({{side * 0.105f, -0.4f, 0.64f}, {side * 0.105f, -0.95f, 0.98f}}, 0.024f, 12, {{0.75f, 0.55f, 0.2f, 1.0f}, 0.7f, 12.0f});
            body.Rod({side * 0.1f, -0.37f, 0.63f}, {side * 0.33f, -0.4f, 0.56f}, 0.013f, 0.013f, 10, dark);
            body.Rod({side * 0.25f, -0.392f, 0.582f}, {side * 0.36f, -0.405f, 0.55f}, 0.018f, 0.018f, 12, kRubber);
            body.Rod({side * 0.2f, -0.375f, 0.62f}, {side * 0.33f, -0.385f, 0.6f}, 0.004f, 0.004f, 6, kSteel);
            const Vec mirror{side * 0.36f, -0.165f, 0.76f};
            body.Rod({side * 0.2f, -0.3f, 0.78f}, mirror, 0.008f, 0.007f, 8, dark);
            const Frame face = Place(mirror).Yaw(side * 16.0f).Pitch(3.0f);
            body.frame = face;
            body.Block({0, 0, 0.016f}, {0.078f, 0.042f, 0.018f}, 0.016f, paint);
            Mark(face.Move({0, 0, -0.0028f}), [&](Painter& paint_) {
                paint_.Box({-0.069f, -0.034f, 0.138f, 0.068f}, 0.014f, {0.36f, 0.43f, 0.51f, 1.0f});
                paint_.depth = -0.0006f;
                paint_.Box({-0.069f, -0.034f, 0.138f, 0.032f}, 0.012f, {0.24f, 0.26f, 0.27f, 1.0f});
            });
            body.frame = {};
        }
        body.Block({0, -0.41f, 0.645f}, {0.14f, 0.012f, 0.035f}, 0.01f, dark);
        std::vector<Clay::Row> nose;
        for (int i = 0; i <= 8; ++i) {
            const float share = static_cast<float>(i) / 8.0f;
            Clay::Row row;
            for (int k = 0; k <= 16; ++k) {
                const float turn = kPi * (static_cast<float>(k) / 16.0f);
                const float wide = 0.27f - 0.13f * share * share;
                row.push_back({std::cos(turn) * wide, -0.56f + std::sin(turn) * (0.225f - 0.07f * share) - 0.1f * share, 0.72f + 0.42f * share});
            }
            nose.push_back(row);
        }
        body.Loft(nose, paint);
        const Frame dial = Place({0, -0.352f, 0.735f}).Pitch(24.0f);
        body.frame = dial;
        body.Block({0, 0, 0.012f}, {0.105f, 0.052f, 0.014f}, 0.012f, dark);
        Mark(dial.Move({0, 0, -0.0028f}), [&](Painter& paint_) {
            paint_.Box({-0.097f, -0.044f, 0.194f, 0.088f}, 0.008f, {0.05f, 0.07f, 0.08f, 1.0f});
            paint_.depth = -0.0006f;
            for (int i = 0; i < 16; ++i) paint_.Box({-0.088f + 0.011f * static_cast<float>(i), 0.012f + 0.0009f * static_cast<float>(i), 0.008f, 0.012f + 0.0006f * static_cast<float>(i)}, 0.001f, i > 12 ? kRed : i < 5 ? Canvas::Mix(accent, kWhite, 0.3f) : Colour{0.2f, 0.24f, 0.27f, 1.0f});
            paint_.Text({-0.09f, -0.036f, 0.09f, 0.036f}, "BloodedVR 1000", 0.014f, kWhite, Align::Left);
            for (int i = 0; i < 4; ++i) paint_.Disc(0.03f + 0.017f * static_cast<float>(i), -0.02f, 0.005f, i == 0 ? kGreen : i == 1 ? kAmber : kInk);
        });
        body.frame = {};
        Mesh& clear = glass;
        const Finish tint{Canvas::Mix(accent, {0.6f, 0.75f, 0.85f, 1.0f}, 0.7f), 0.0f, 1.0f};
        for (int row = 0; row < 6; ++row) {
            for (int i = 0; i < 14; ++i) {
                const auto at = [&](int r, int k) {
                    const float up = static_cast<float>(r) / 6.0f;
                    const float turn = kPi * (0.12f + 0.76f * static_cast<float>(k) / 14.0f);
                    return Vec{std::cos(turn) * (0.25f - 0.09f * up * up), -0.52f + std::sin(turn) * 0.18f + 0.15f * up, 0.78f - 0.1f * up + 0.05f * std::sin(turn)};
                };
                const float shine = 0.1f + 0.1f * std::max(0.0f, std::sin(static_cast<float>(i) * 0.9f + static_cast<float>(row) * 0.5f)) + (row == 5 ? 0.12f : 0.0f);
                const Vec corners[] = {at(row, i), at(row, i + 1), at(row + 1, i + 1), at(row + 1, i)};
                const int first = static_cast<int>(clear.positions.size() / 3);
                for (const Vec& corner : corners) {
                    const Vec moved = Bend(corner, fit);
                    clear.positions.insert(clear.positions.end(), {moved.x, moved.y, moved.z});
                    clear.uvs.insert(clear.uvs.end(), {Pack::LoadFont().white[0], Pack::LoadFont().white[1]});
                    clear.colours.insert(clear.colours.end(), {tint.base[0], tint.base[1], tint.base[2], shine});
                }
                clear.triangles.insert(clear.triangles.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
            }
        }
        body.frame = {{0, -0.98f, 1.2f}, {0, 0, 1}, {0, 1, 0}, {-1, 0, 0}};
        body.Torus({}, 0.23f, 0.065f, 0.0f, 2.0f * kPi, 30, 12, kRubber);
        body.Torus({}, 0.18f, 0.018f, 0.0f, 2.0f * kPi, 28, 8, dark);
        for (int i = 0; i < 5; ++i) {
            const float turn = 2.0f * kPi * static_cast<float>(i) / 5.0f;
            body.Rod({std::cos(turn) * 0.03f, std::sin(turn) * 0.03f, 0}, {std::cos(turn) * 0.18f, std::sin(turn) * 0.18f, 0}, 0.014f, 0.01f, 8, dark);
        }
        body.frame = {};
    }

    void Cabin::MakeChopper() {
        const Finish paint{{0.045f, 0.045f, 0.052f, 1.0f}, 0.9f, 16.0f};
        const auto tank = [](float z, float turn) {
            const float share = std::clamp((z + 0.02f) / 0.56f, 0.0f, 1.0f);
            const float round = std::sqrt(std::max(share * (2.05f - share * 1.02f) * (1.0f - 0.55f * Soft(0.8f, 1.0f, share)), 0.0f));
            return Vec{std::cos(turn) * (0.02f + 0.13f * round), -0.7f + std::sin(turn) * (0.02f + 0.085f * round) + 0.06f * share, z};
        };
        std::vector<Clay::Row> rows;
        for (const float z : Steps(-0.02f, 0.54f, 16)) {
            Clay::Row row;
            for (int i = 0; i <= 24; ++i) row.push_back(tank(z, -0.6f + (kPi + 1.2f) * static_cast<float>(i) / 24.0f));
            rows.push_back(row);
        }
        body.Loft(rows, paint);
        for (const float side : {-1.0f, 1.0f}) {
            for (int tongue = 0; tongue < 4; ++tongue) {
                const float centre = 0.25f + 0.32f * static_cast<float>(tongue);
                const float back = 0.2f + 0.07f * std::fabs(static_cast<float>(tongue) - 1.2f);
                for (int layer = 0; layer < 2; ++layer) {
                    std::vector<Clay::Row> flame(3);
                    for (const float share : Steps(0.0f, 1.0f, 8)) {
                        const float z = 0.52f + (back + 0.05f * static_cast<float>(layer) - 0.52f) * share;
                        const float wide = (layer == 0 ? 0.17f : 0.1f) * (1.0f - share) + 0.004f;
                        const float middle = centre + 0.07f * std::sin(share * 5.0f + static_cast<float>(tongue));
                        for (int k = 0; k < 3; ++k) {
                            const float turn = middle + wide * static_cast<float>(k - 1);
                            const Vec at = tank(z, side > 0.0f ? turn : kPi - turn);
                            flame[static_cast<std::size_t>(k)].push_back(at + Unit({at.x, at.y + 0.66f, 0}) * (0.0016f + 0.0012f * static_cast<float>(layer)));
                        }
                    }
                    body.Loft(flame, layer == 0 ? Finish{{0.95f, 0.3f, 0.04f, 1.0f}, 0.5f, 14.0f} : Finish{{1.0f, 0.75f, 0.12f, 1.0f}, 0.4f, 14.0f});
                }
            }
            body.Tube(Curve({{side * 0.055f, -0.42f, 0.6f}, {side * 0.1f, -0.33f, 0.62f}, {side * 0.21f, -0.24f, 0.63f}, {side * 0.33f, -0.235f, 0.58f}, {side * 0.4f, -0.27f, 0.47f}}, 6), 0.0135f, 12, kChrome);
            body.Rod({side * 0.362f, -0.25f, 0.53f}, {side * 0.408f, -0.277f, 0.44f}, 0.0205f, 0.0205f, 12, kRubber);
            body.Rod({side * 0.35f, -0.245f, 0.555f}, {side * 0.44f, -0.27f, 0.5f}, 0.0045f, 0.004f, 6, kChrome);
            const Vec mirror{side * 0.41f, -0.11f, 0.57f};
            body.Rod({side * 0.33f, -0.23f, 0.58f}, mirror, 0.005f, 0.005f, 8, kChrome);
            const Frame face = Place(mirror).Yaw(side * 20.0f).Pitch(4.0f);
            body.frame = face;
            body.Spin({}, {{0.042f, -0.002f}, {0.047f, -0.005f}, {0.05f, 0.002f}, {0.036f, 0.02f}, {0.001f, 0.026f}}, 24, kChrome);
            Mark(face.Move({0, 0, -0.0022f}), [&](Painter& paint_) {
                paint_.Disc(0, 0, 0.043f, {0.36f, 0.43f, 0.51f, 1.0f});
                paint_.depth = -0.0006f;
                paint_.Arc(0, 0, 0.0f, 0.043f, kPi, 2.0f * kPi, {0.24f, 0.26f, 0.27f, 1.0f});
            });
            body.frame = {};
            body.Tube({{side * 0.085f, -0.42f, 0.62f}, {side * 0.085f, -0.98f, 1.52f}}, 0.022f, 12, kChrome);
            for (const float lean : {0.0f, 1.0f}) {
                const Vec foot{side * 0.05f, -1.04f, 0.2f + 0.02f * lean};
                const Vec top{side * 0.12f, -0.83f, lean > 0.0f ? 0.36f : 0.06f};
                for (int fin = 0; fin < 6; ++fin) {
                    const Vec at = Between(foot, top, 0.25f + 0.13f * static_cast<float>(fin));
                    body.frame = {at, {1, 0, 0}, Unit(Cross(Unit(top - foot), {1, 0, 0})), Unit(top - foot)};
                    body.Spin({}, {{0.03f, -0.004f}, {0.058f, -0.003f}, {0.058f, 0.003f}, {0.03f, 0.004f}}, 16, kSteel);
                }
                body.frame = {};
                body.Rod(foot, top, 0.036f, 0.036f, 12, {{0.1f, 0.1f, 0.11f, 1.0f}, 0.3f, 12.0f});
                body.Block(top, {0.05f, 0.026f, 0.045f}, 0.02f, kChrome);
            }
            if (side > 0.0f) for (const float drop : {0.0f, 0.06f}) body.Tube(Curve({{0.16f, -0.86f, 0.36f - drop * 4.0f}, {0.21f, -0.95f, 0.36f - drop * 4.0f}, {0.22f, -1.02f - drop, 0.1f}, {0.21f, -1.02f - drop, -0.9f}}, 6), 0.024f, 12, kChrome);
        }
        body.Block({0, -0.425f, 0.615f}, {0.12f, 0.016f, 0.03f}, 0.014f, kChrome);
        const Frame lamp = Place({0, -0.42f, 0.86f});
        body.frame = lamp;
        body.Spin({}, {{0.001f, -0.13f}, {0.04f, -0.12f}, {0.075f, -0.08f}, {0.088f, -0.02f}, {0.09f, 0.03f}, {0.098f, 0.035f}, {0.098f, 0.05f}}, 28, kChrome);
        const Frame dial = Frame{{0, -0.6f, 0.17f}, {1, 0, 0}, {0, 0.34f, 0.94f}, {0, -0.94f, 0.34f}};
        body.frame = dial;
        body.Block({0, 0.0f, 0.02f}, {0.05f, 0.1f, 0.016f}, 0.014f, kChrome);
        Gauge(dial.Move({0, 0.03f, -0.004f}), 0.042f, kChrome, 0.12f, "BloodedVR", {0.92f, 0.9f, 0.82f, 1.0f}, kInk);
        body.frame = {};
        std::vector<Clay::Row> saddle;
        for (const float z : Steps(-0.42f, 0.02f, 12)) {
            Clay::Row row;
            const float share = (z + 0.42f) / 0.44f;
            const float wide = 0.17f - 0.1f * Soft(0.45f, 1.0f, share);
            for (int i = 0; i <= 12; ++i) {
                const float side = static_cast<float>(i) / 6.0f - 1.0f;
                row.push_back({side * wide, -0.735f - 0.035f * side * side * side * side + 0.05f * Soft(0.35f, 0.0f, share) + 0.01f * side * side, z});
            }
            saddle.push_back(row);
        }
        body.Loft(saddle, {{0.16f, 0.075f, 0.035f, 1.0f}, 0.3f, 10.0f});
        for (int i = 0; i < 18; ++i) {
            const float share = static_cast<float>(i / 2) / 9.0f;
            const float wide = (0.17f - 0.1f * Soft(0.45f, 1.0f, share)) * 0.9f;
            const float side = i % 2 == 0 ? -1.0f : 1.0f;
            body.Block({side * wide, -0.747f + 0.05f * Soft(0.35f, 0.0f, share), -0.42f + 0.44f * share}, {0.006f, 0.005f, 0.006f}, 0.005f, kChrome);
        }
        body.Tube(Curve({{-0.11f, -0.72f, -0.44f}, {-0.1f, -0.36f, -0.56f}, {0.0f, -0.24f, -0.59f}, {0.1f, -0.36f, -0.56f}, {0.11f, -0.72f, -0.44f}}, 6), 0.012f, 10, kChrome);
        body.frame = {{0, -1.0f, 1.56f}, {0, 0, 1}, {0, 1, 0}, {-1, 0, 0}};
        body.Torus({}, 0.29f, 0.05f, 0.0f, 2.0f * kPi, 34, 12, kRubber);
        body.Torus({}, 0.25f, 0.014f, 0.0f, 2.0f * kPi, 30, 8, kChrome);
        for (int i = 0; i < 18; ++i) {
            const float turn = 2.0f * kPi * static_cast<float>(i) / 18.0f;
            body.Rod({std::cos(turn) * 0.02f, std::sin(turn) * 0.02f, i % 2 == 0 ? 0.02f : -0.02f}, {std::cos(turn) * 0.25f, std::sin(turn) * 0.25f, 0}, 0.003f, 0.003f, 5, kChrome);
        }
        body.frame = {};
    }

    Mesh Screen(const CarShape::Dial& dial, int power, const Colour& accent, const Fit& fit) {
        if (dial.air) return FlightScreen(dial, power, accent, fit);
        Mesh mesh;
        Cabin::Paint(mesh, Cabin::ScreenPlace().Move({0, 0, -0.0008f}), fit, [&](Painter& paint) {
            const Colour back{0.045f, 0.05f, 0.065f, 1.0f};
            const Colour card{0.09f, 0.1f, 0.125f, 1.0f};
            const Colour bright = Canvas::Mix(accent, kWhite, 0.3f);
            paint.Box({-0.18f, -0.11f, 0.36f, 0.22f}, 0.006f, back);
            paint.depth = -0.0006f;
            paint.Box({-0.172f, -0.102f, 0.13f, 0.204f}, 0.006f, card);
            paint.Box({-0.034f, -0.102f, 0.206f, 0.204f}, 0.006f, {0.075f, 0.11f, 0.105f, 1.0f});
            paint.depth = -0.0012f;
            paint.Text({-0.17f, 0.012f, 0.126f, 0.075f}, Digits(dial.speed), 0.072f, kWhite);
            paint.Text({-0.17f, -0.004f, 0.126f, 0.018f}, dial.miles ? "mph" : "km/h", 0.015f, kGrey);
            const char* gears[] = {"R", "N", "D"};
            const int now = dial.gear < 0 ? 0 : dial.gear == 0 ? 1 : 2;
            for (int i = 0; i < 3; ++i) paint.Text({-0.158f + 0.034f * static_cast<float>(i), -0.036f, 0.034f, 0.022f}, gears[i], 0.02f, i == now ? bright : Colour{0.3f, 0.32f, 0.36f, 1.0f});
            for (int i = 0; i < 12; ++i) paint.Box({-0.162f + 0.0093f * static_cast<float>(i), -0.062f, 0.0072f, 0.014f}, 0.0012f, i < power ? bright : Colour{0.17f, 0.18f, 0.21f, 1.0f});
            paint.Text({-0.168f, -0.094f, 0.12f, 0.016f}, "BloodedVR E   314 mi", 0.0125f, kGrey);
            paint.Line(-0.026f, -0.06f, 0.05f, -0.02f, 0.009f, {0.2f, 0.25f, 0.24f, 1.0f});
            paint.Line(0.05f, -0.02f, 0.164f, -0.034f, 0.009f, {0.2f, 0.25f, 0.24f, 1.0f});
            paint.Line(0.05f, -0.02f, 0.036f, 0.092f, 0.011f, {0.2f, 0.25f, 0.24f, 1.0f});
            paint.Line(0.04f, 0.056f, 0.16f, 0.068f, 0.007f, {0.2f, 0.25f, 0.24f, 1.0f});
            paint.depth = -0.0018f;
            paint.Line(0.022f, -0.035f, 0.05f, -0.02f, 0.005f, bright);
            paint.Line(0.05f, -0.02f, 0.042f, 0.056f, 0.005f, bright);
            paint.Line(0.042f, 0.056f, 0.13f, 0.065f, 0.005f, bright);
            paint.Shape({{0.012f, -0.05f}, {0.03f, -0.028f}, {0.006f, -0.034f}}, kWhite);
            paint.Disc(0.13f, 0.065f, 0.007f, kRed);
        });
        return mesh;
    }
}
