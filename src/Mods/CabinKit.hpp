#pragma once

#include "CarCabin.hpp"
#include "Clay.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace BloodedVR::CarCabin {
    using namespace Shape;
    using Canvas::Align;
    using Canvas::Mesh;
    using Canvas::Painter;

    enum Kind { Tuner, Sport, Muscle, Super, Race, Rally, Truck, Bike, Chopper, Electric, Plane, Jet, Copter };

    using Profile = std::vector<std::array<float, 2>>;

    inline const Colour kBlack{0.03f, 0.03f, 0.036f, 1.0f};
    inline const Colour kInk{0.055f, 0.055f, 0.065f, 1.0f};
    inline const Colour kWhite{0.95f, 0.95f, 0.97f, 1.0f};
    inline const Colour kGrey{0.6f, 0.61f, 0.65f, 1.0f};
    inline const Colour kRed{0.92f, 0.13f, 0.1f, 1.0f};
    inline const Colour kGreen{0.2f, 0.85f, 0.4f, 1.0f};
    inline const Colour kAmber{1.0f, 0.62f, 0.12f, 1.0f};
    inline const Colour kBlue{0.25f, 0.6f, 1.0f, 1.0f};
    inline const Finish kChrome{{0.62f, 0.64f, 0.68f, 1.0f}, 0.9f, 10.0f};
    inline const Finish kSteel{{0.42f, 0.43f, 0.46f, 1.0f}, 0.5f, 14.0f};
    inline const Finish kRubber{{0.05f, 0.05f, 0.055f, 1.0f}, 0.08f, 10.0f};
    inline const Finish kPlastic{{0.09f, 0.09f, 0.1f, 1.0f}, 0.22f, 16.0f};
    inline const Finish kHole{{0.012f, 0.012f, 0.015f, 1.0f}, 0.0f, 1.0f};
    inline const Finish kCarbonDark{{0.045f, 0.045f, 0.05f, 1.0f}, 0.3f, 12.0f};
    inline const Finish kCarbonLight{{0.13f, 0.13f, 0.14f, 1.0f}, 0.45f, 12.0f};

    inline float Soft(float from, float to, float value) {
        const float share = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
        return share * share * (3.0f - 2.0f * share);
    }

    inline float Bump(float x, float centre, float half) { return 1.0f - Soft(half * 0.7f, half * 1.3f, std::fabs(x - centre)); }

    struct Skin {
        Finish dash{{0.16f, 0.16f, 0.178f, 1.0f}, 0.16f, 12.0f};
        Finish lower{{0.13f, 0.13f, 0.143f, 1.0f}, 0.12f, 12.0f};
        Finish trim{{0.3f, 0.31f, 0.34f, 1.0f}, 0.4f, 14.0f};
        Finish door{{0.15f, 0.15f, 0.166f, 1.0f}, 0.14f, 12.0f};
        Finish seat{{0.135f, 0.135f, 0.148f, 1.0f}, 0.16f, 10.0f};
        Finish insert{{0.2f, 0.2f, 0.22f, 1.0f}, 0.1f, 10.0f};
        Finish thread{{0.8f, 0.8f, 0.82f, 1.0f}, 0.0f, 1.0f};
        Finish metal = kSteel;
        Finish roof{{0.2f, 0.2f, 0.215f, 1.0f}, 0.05f, 8.0f};
        Finish floor{{0.115f, 0.115f, 0.125f, 1.0f}, 0.03f, 6.0f};
        Finish pillar{{0.15f, 0.15f, 0.16f, 1.0f}, 0.12f, 12.0f};
        Finish paint{{0.5f, 0.05f, 0.05f, 1.0f}, 0.7f, 18.0f};
    };

    struct Room {
        float left = -0.47f;
        float right = 1.1f;
        float belt = -0.235f;
        float roof = 0.235f;
        float header = 0.42f;
        float cowl = 1.03f;
        float dash = -0.17f;
        float back = -0.72f;
        float seat = -0.66f;
        float middle = 0.35f;
        float mate = 0.7f;
    };

    struct Foil {
        float out = 0.0f;
        float up = 0.0f;
        float front = 0.0f;
        float back = 0.0f;
        float thick = 0.0f;
    };

    class Cabin {
    public:
        Cabin(int kind, const Colour& accent, const Fit& fit) : kind(kind), accent(accent), fit(fit) {
            const auto bend = [fit](Vec& at, Colour& colour) {
                const float deep = 0.45f + 0.55f * Soft(-fit.floor, -0.3f, at.y);
                const float under = 1.0f - 0.3f * Soft(0.58f, 0.7f, at.z) * Soft(-0.34f, -0.46f, at.y);
                for (int i = 0; i < 3; ++i) colour[i] *= deep * under;
                at = Bend(at, fit);
            };
            for (Clay* part : {&body, &marked, &stick, &gas, &brake}) part->change = bend;
            guard.change = [fit](Vec& at, Colour&) { at = Bend(at, fit); };
            Dress();
        }

        Inside Finished() {
            Make();
            Inside inside;
            body.Pour(inside.body, true);
            marked.Pour(inside.marks, true);
            Join(inside.marks, marks);
            inside.glass = glass;
            guard.Pour(inside.guard, true);
            stick.Pour(inside.stick.mesh, true);
            gas.Pour(inside.gas.mesh, true);
            brake.Pour(inside.brake.mesh, true);
            rotor.Pour(inside.blades, true);
            inside.haze = haze;
            const Vec hub = Bend(rotorAt, fit);
            inside.hub = {hub.x, hub.y, hub.z};
            inside.upright = turnsUpright;
            for (const auto& [part, from] : {std::pair{&inside.stick, stickAt}, std::pair{&inside.gas, gasAt}, std::pair{&inside.brake, brakeAt}}) {
                const Vec at = Bend(from, fit);
                part->at = {at.x, at.y, at.z};
                for (std::size_t i = 0; i < part->mesh.positions.size(); ++i) part->mesh.positions[i] -= part->at[i % 3];
            }
            inside.screen = kind >= Electric;
            return inside;
        }

        static Vec Bend(Vec at, const Fit& fit) {
            const float ahead = Soft(0.05f, 0.45f, at.z);
            const float rise = std::clamp(0.32f - fit.low, -0.25f, 0.03f) - std::max(fit.far - 0.4f, 0.0f) * 0.18f;
            at.y += rise * ahead * Soft(0.12f, -0.1f, at.y) * Soft(-fit.floor, -fit.floor + 0.3f, at.y);
            at.z += (fit.far - 0.4f) * ahead;
            return at;
        }

        const Skin& Looks() const { return skin; }
        const Room& Space() const { return room; }

        static void Paint(Mesh& into, const Frame& plane, const Fit& fit, const std::function<void(Painter&)>& draw) {
            Mesh flat;
            Painter paint(flat, Pack::LoadFont());
            draw(paint);
            for (std::size_t i = 0; i + 2 < flat.positions.size(); i += 3) {
                const Vec at = Bend(plane.At({flat.positions[i], flat.positions[i + 1], flat.positions[i + 2]}), fit);
                flat.positions[i] = at.x;
                flat.positions[i + 1] = at.y;
                flat.positions[i + 2] = at.z;
            }
            Join(into, flat);
        }

        static Frame ScreenPlace() { return Frame{{0.33f, -0.27f, 0.555f}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}.Yaw(12.0f).Pitch(9.0f); }

    private:
        static void Join(Mesh& into, const Mesh& more) {
            const int first = static_cast<int>(into.positions.size() / 3);
            into.positions.insert(into.positions.end(), more.positions.begin(), more.positions.end());
            into.uvs.insert(into.uvs.end(), more.uvs.begin(), more.uvs.end());
            into.colours.insert(into.colours.end(), more.colours.begin(), more.colours.end());
            for (const int corner : more.triangles) into.triangles.push_back(first + corner);
        }

        void Mark(const Frame& plane, const std::function<void(Painter&)>& draw) { Paint(marks, plane, fit, draw); }
        void Glass(const Frame& plane, const std::function<void(Painter&)>& draw) { Paint(glass, plane, fit, draw); }
        static Frame Place(const Vec& at) { return {at, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; }
        Frame Back(float x) const { return Place({x, room.seat + 0.02f, -0.24f}).Pitch(-14.0f); }

        void Dress();
        void Make();

        void Sweep(const Profile& profile, const std::vector<float>& across, const Finish& finish, const std::function<Vec(Vec)>& shape = {}) {
            std::vector<Clay::Row> rows;
            for (const auto& [y, z] : profile) {
                Clay::Row row;
                for (const float x : across) row.push_back(shape ? shape({x, y, z}) : Vec{x, y, z});
                rows.push_back(row);
            }
            body.frame = {};
            body.Loft(rows, finish);
        }

        static std::vector<float> Steps(float from, float to, int count) {
            std::vector<float> steps;
            for (int i = 0; i <= count; ++i) steps.push_back(from + (to - from) * static_cast<float>(i) / static_cast<float>(count));
            return steps;
        }

        void Carbon(const Frame& plane, float wide, float high) {
            constexpr float kCell = 0.0095f;
            body.frame = plane;
            const int columns = std::max(static_cast<int>(wide / kCell), 1);
            const int rows = std::max(static_cast<int>(high / kCell), 1);
            const float x = wide / static_cast<float>(columns);
            const float y = high / static_cast<float>(rows);
            for (int row = 0; row < rows; ++row) {
                for (int i = 0; i < columns; ++i) {
                    const float left = -wide * 0.5f + x * static_cast<float>(i);
                    const float low = -high * 0.5f + y * static_cast<float>(row);
                    body.Flat({left, low, 0}, {left + x, low, 0}, {left + x, low + y, 0}, {left, low + y, 0}, (i + row) / 2 % 2 == 0 ? kCarbonDark : kCarbonLight);
                }
            }
        }

        void Button(const Frame& at, float x, float y, float wide, float high, const Finish& finish, float out = 0.004f) {
            body.frame = at;
            body.Block({x, y, 0.0f}, {wide * 0.5f, high * 0.5f, out}, 0.0025f, finish);
        }

        void Knob(const Frame& at, float x, float y, float radius, const Finish& finish) {
            body.frame = at.Move({x, y, 0.0f});
            const float deep = radius * 0.9f;
            body.Spin({}, {{0.001f, -deep}, {radius * 0.78f, -deep}, {radius * 0.9f, -deep * 0.86f}, {radius, 0.0f}}, 18, finish);
            Mark(at.Move({x, y, -deep - 0.0006f}), [&](Painter& paint) { paint.Line(0.0f, radius * 0.25f, 0.0f, radius * 0.7f, radius * 0.16f, kWhite); });
        }

        void Toggle(const Frame& at, float x, float y, bool on, const Colour& tip) {
            body.frame = at.Move({x, y, 0.0f});
            body.Spin({}, {{0.001f, -0.004f}, {0.007f, -0.004f}, {0.009f, 0.0f}}, 10, kSteel);
            const Vec end{0.0f, on ? 0.011f : -0.011f, -0.021f};
            body.Rod({0, 0, -0.003f}, end, 0.0022f, 0.0034f, 8, kChrome);
            body.Block(end, {0.0045f, 0.0045f, 0.0045f}, 0.0045f, {tip, 0.4f, 12.0f});
        }

        void RoundVent(const Frame& at, float radius, const Finish& ring) {
            body.frame = at;
            body.Spin({}, {{0.001f, 0.012f}, {radius, 0.012f}}, 28, kHole);
            body.Spin({}, {{radius * 0.97f, 0.012f}, {radius, -0.004f}, {radius * 1.1f, -0.009f}, {radius * 1.2f, -0.004f}, {radius * 1.24f, 0.016f}}, 32, ring);
            body.frame = at.Roll(20.0f);
            for (const float x : {-0.5f, 0.0f, 0.5f}) body.Block({x * radius, 0.0f, 0.002f}, {0.0016f, radius * std::sqrt(1.0f - x * x) * 0.96f, 0.005f}, 0.001f, kPlastic);
            body.Block({0.0f, 0.0f, -0.002f}, {radius * 0.96f, 0.0024f, 0.004f}, 0.001f, ring);
        }

        void SlatVent(const Frame& at, float wide, float high, int slats, const Finish& frame) {
            body.frame = at;
            body.Flat({-wide * 0.5f, -high * 0.5f, 0.008f}, {wide * 0.5f, -high * 0.5f, 0.008f}, {wide * 0.5f, high * 0.5f, 0.008f}, {-wide * 0.5f, high * 0.5f, 0.008f}, kHole);
            for (int i = 0; i < slats; ++i) {
                const float y = high * ((static_cast<float>(i) + 0.5f) / static_cast<float>(slats) - 0.5f);
                body.Block({0.0f, y, 0.0f}, {wide * 0.5f, 0.0016f, 0.0055f}, 0.001f, kPlastic);
            }
            body.Block({0.0f, high * 0.5f, 0.0f}, {wide * 0.5f + 0.004f, 0.0035f, 0.0075f}, 0.002f, frame);
            body.Block({0.0f, -high * 0.5f, 0.0f}, {wide * 0.5f + 0.004f, 0.0035f, 0.0075f}, 0.002f, frame);
            body.Block({wide * 0.5f, 0.0f, 0.0f}, {0.0035f, high * 0.5f, 0.0075f}, 0.002f, frame);
            body.Block({-wide * 0.5f, 0.0f, 0.0f}, {0.0035f, high * 0.5f, 0.0075f}, 0.002f, frame);
            body.Block({wide * 0.16f, 0.0f, -0.007f}, {0.004f, high * 0.2f, 0.003f}, 0.0015f, frame);
        }

        void HexVent(const Frame& at, float radius, const Finish& ring) {
            body.frame = at.Roll(30.0f);
            body.Spin({}, {{0.001f, 0.014f}, {radius, 0.014f}}, 6, kHole);
            body.Spin({}, {{radius, 0.014f}, {radius * 1.02f, -0.004f}}, 6, kPlastic);
            body.Spin({}, {{radius * 1.02f, -0.004f}, {radius * 1.2f, -0.006f}, {radius * 1.24f, 0.012f}}, 6, ring);
            body.frame = at;
            for (const float y : {-0.4f, 0.0f, 0.4f}) body.Block({0.0f, y * radius, 0.002f}, {radius * (0.98f - std::fabs(y) * 0.5f), 0.0018f, 0.006f}, 0.001f, kPlastic);
        }

        void Gauge(const Frame& at, float radius, const Finish& ring, float share, const std::string& label, const Colour& face = kBlack, const Colour& ink = kWhite) {
            body.frame = at;
            body.Spin({}, {{radius * 0.98f, 0.003f}, {radius * 1.02f, -0.006f}, {radius * 1.12f, -0.009f}, {radius * 1.2f, -0.004f}, {radius * 1.22f, 0.03f}}, 30, ring);
            Mark(at, [&](Painter& paint) {
                paint.Arc(0.0f, 0.0f, 0.0f, radius, 0.0f, 2.0f * kPi, face, kPi / 16.0f);
                paint.depth = -0.0008f;
                const auto way = [](float part) { return (225.0f - 270.0f * part) / 180.0f * kPi; };
                for (int i = 0; i <= 8; ++i) {
                    const float turn = way(static_cast<float>(i) / 8.0f);
                    const float inner = i % 2 == 0 ? 0.72f : 0.8f;
                    paint.Line(std::cos(turn) * radius * inner, std::sin(turn) * radius * inner, std::cos(turn) * radius * 0.9f, std::sin(turn) * radius * 0.9f, radius * 0.045f, i >= 7 ? kRed : ink);
                }
                if (!label.empty()) paint.Text({-radius * 0.6f, -radius * 0.72f, radius * 1.2f, radius * 0.36f}, label, radius * 0.3f, ink);
                const float turn = way(share);
                paint.depth = -0.0016f;
                paint.Line(-std::cos(turn) * radius * 0.16f, -std::sin(turn) * radius * 0.16f, std::cos(turn) * radius * 0.78f, std::sin(turn) * radius * 0.78f, radius * 0.06f, kRed);
                paint.Disc(0.0f, 0.0f, radius * 0.11f, kInk);
            });
        }

        void Shell();
        void Roof();
        void Door(float x, float inward);
        void Dash(const std::vector<std::pair<Profile, Finish>>& bands, float hood, float lift);
        void Tunnel(float top, float wide);
        void Boot(const Vec& at, const Finish& finish);
        void Seat(float x, bool racing);
        void Belt(float x);
        void Mirror();
        void Pedals();
        void Cage(const Finish& paint);
        void Hood(float low, float scoop);
        void SideMirrors();
        void Guard();

        void Pane(int rows, int columns, const Colour& tint, float shine, const std::function<Vec(float, float)>& at);
        void Wing(float side, const Foil& root, const Foil& tip, const Finish& finish, const Finish& end);
        void Spinner(int blades, float radius, float wide, bool upright);
        void Bezel(const Vec& foot, float thick);
        void Switches(const Frame& panel, float wide, float high, int rows, int columns);

        void MakeTuner();
        void MakeSport();
        void MakeMuscle();
        void MakeSuper();
        void MakeRace();
        void MakeRally();
        void MakeTruck();
        void MakeElectric();
        void MakeBike();
        void MakeChopper();
        void MakePlane();
        void MakeJet();
        void MakeCopter();

        const int kind;
        const Colour accent;
        const Fit fit;
        Skin skin;
        Room room;
        Clay body;
        Clay marked;
        Clay stick;
        Clay gas;
        Clay brake;
        Clay guard;
        Clay rotor;
        Mesh marks;
        Mesh glass;
        Mesh haze;
        bool turnsUpright = false;
        Vec rotorAt;
        Vec stickAt{0.35f, -0.62f, 0.3f};
        Vec gasAt{0.15f, -0.8f, 0.84f};
        Vec brakeAt{0.02f, -0.8f, 0.82f};
    };

    Mesh FlightScreen(const CarShape::Dial& dial, int power, const Colour& accent, const Fit& fit);
}
