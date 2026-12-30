#include "CarInterior.hpp"
#include "CarCabin.hpp"
#include "Palette.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <exception>
#include <memory>
#include <thread>
#include <utility>

namespace BloodedVR::CarInterior {
    namespace {
        using Scene::Depth;
        using Scene::Quaternion;
        using Scene::Vector3;

        constexpr double kRebuild = 0.3;
        constexpr double kRepaint = 0.1;
        constexpr float kUnderFloor = 0.08f;
        constexpr float kFloorStep = 0.05f;
        constexpr float kGuard = 0.8f;
        constexpr float kPedalTurn = 13.0f;
        constexpr int kPower = 12;
        constexpr float kLever = 16.0f;
        constexpr float kPropellerTurn = 1300.0f;
        constexpr float kRotorTurn = 900.0f;
        constexpr float kBlurred = 0.2f;

        struct Plan {
            int kind = -1;
            Canvas::Colour accent{};
            CarCabin::Fit fit;

            bool operator==(const Plan& other) const = default;
        };

        struct Work {
            Plan plan;
            CarCabin::Inside inside;
            std::atomic<bool> done{false};
        };

        struct Room {
            Scene::Holder holder{false};
            Scene::Surface body{holder, Depth::Solid, 0};
            Scene::Surface stick{holder, Depth::Solid, 1};
            Scene::Surface gas{holder, Depth::Solid, 1};
            Scene::Surface brake{holder, Depth::Solid, 1};
            Scene::Surface marks{holder, Depth::Decal, 2};
            Scene::Surface screen{holder, Depth::Decal, 3};
            Scene::Surface guard{holder, Depth::Guard, 4};
            Scene::Surface blades{holder, Depth::Solid, 1};
            Scene::Surface haze{holder, false, 4};
            Scene::Surface glass{holder, false, 5};

            bool Alive() const {
                return holder.Alive() && body.Alive() && stick.Alive() && gas.Alive() && brake.Alive() && marks.Alive() && screen.Alive() && guard.Alive() && blades.Alive() && haze.Alive() && glass.Alive();
            }
        };

        std::shared_ptr<Work> work;
        std::shared_ptr<Work> built;
        std::unique_ptr<Room> room;
        CarCabin::Fit fit;
        CarShape::Dial dial;
        std::array<float, 2> lean{};
        float turned = 0.0f;
        int power = 0;
        double begun = -10.0;
        double painted = -10.0;
        bool fresh = false;

        std::shared_ptr<Work> Begin(const Plan& plan) {
            auto made = std::make_shared<Work>();
            made->plan = plan;
            std::thread([made] {
                try {
                    made->inside = CarCabin::Build(made->plan.kind, made->plan.accent, made->plan.fit);
                } catch (const std::exception&) {
                    made->inside = {};
                }
                made->done.store(true, std::memory_order_release);
            }).detach();
            return made;
        }

        void Measure(const State& state) {
            fit.far = state.far;
            fit.low = state.low;
            const float floor = std::clamp(state.height - kUnderFloor, 0.7f, 1.1f);
            if (std::fabs(floor - fit.floor) > kFloorStep * 0.8f) fit.floor = std::round(floor / kFloorStep) * kFloorStep;
        }

        void Fill() {
            const CarCabin::Inside& inside = built->inside;
            room->body.Draw(inside.body);
            room->marks.Draw(inside.marks);
            room->glass.Draw(inside.glass);
            room->stick.Draw(inside.stick.mesh);
            room->gas.Draw(inside.gas.mesh);
            room->brake.Draw(inside.brake.mesh);
            room->guard.Draw(Scene::SolidShapes() ? inside.guard : Canvas::Mesh{});
            room->blades.Draw(inside.blades);
            room->haze.Draw(inside.haze);
            room->screen.SetActive(inside.screen);
            painted = -10.0;
        }

        void Press(Scene::Surface& pedal, const CarCabin::Part& part, float share) {
            const Vector3 hinge(0.0f, 0.27f, 0.03f);
            const Quaternion turn = Scene::Euler(-kPedalTurn * std::clamp(share, 0.0f, 1.0f), 0.0f, 0.0f);
            pedal.SetLocal(Vector3(part.at[0], part.at[1], part.at[2]) + hinge - Scene::Turn(turn, hinge), turn, {1, 1, 1});
        }

        void Shift(const State& state, float seconds) {
            const std::array<float, 2> target = state.dial.air ? std::array<float, 2>{0.0f, kLever * (state.power * 2.0f - 1.0f)} : CarCabin::Lever(built->plan.kind, state.shifting ? 0 : state.dial.gear);
            const float share = 1.0f - std::exp(-18.0f * seconds);
            for (std::size_t i = 0; i < lean.size(); ++i) lean[i] += (target[i] - lean[i]) * share;
            const CarCabin::Part& stick = built->inside.stick;
            room->stick.SetLocal({stick.at[0], stick.at[1], stick.at[2]}, Scene::Euler(lean[1], 0.0f, -lean[0]), {1, 1, 1});
        }

        void Spin(const State& state, float seconds) {
            const CarCabin::Inside& inside = built->inside;
            if (inside.blades.triangles.empty()) return;
            turned = std::fmod(turned + (inside.upright ? kRotorTurn : kPropellerTurn) * state.spin * seconds, 360.0f);
            const Quaternion turn = inside.upright ? Scene::Euler(0.0f, turned, 0.0f) : Scene::Euler(0.0f, 0.0f, -turned);
            const Vector3 hub(inside.hub[0], inside.hub[1], inside.hub[2]);
            room->blades.SetActive(inside.upright || state.spin < kBlurred);
            room->haze.SetActive(state.spin >= kBlurred);
            room->blades.SetLocal(hub, turn, {1, 1, 1});
            room->haze.SetLocal(hub, turn, {1, 1, 1});
        }

        void Paint(const State& state, double now) {
            const int strength = std::clamp(static_cast<int>(std::lround((state.dial.air ? state.power : state.gas) * static_cast<float>(kPower))), 0, kPower);
            if (!built->inside.screen || now - painted < kRepaint || (painted > 0.0 && state.dial == dial && strength == power)) return;
            painted = now;
            dial = state.dial;
            power = strength;
            room->screen.Draw(CarCabin::Screen(dial, power, built->plan.accent, built->plan.fit));
        }
    }

    void Show(const State& state, double now, float seconds) {
        Measure(state);
        const Plan plan{state.kind, Palette::Current().accent, fit};
        if (!work && (!built || plan != built->plan) && now - begun > kRebuild) {
            work = Begin(plan);
            begun = now;
        }
        if (work && work->done.load(std::memory_order_acquire)) {
            built = std::exchange(work, nullptr);
            fresh = true;
        }
        if (!built) return;
        if (!room || !room->Alive()) {
            room.reset();
            room = std::make_unique<Room>();
            room->holder.AttachView();
            room->holder.SetScale(1.0f);
            fresh = true;
        }
        if (std::exchange(fresh, false)) Fill();
        room->holder.SetLocal(state.seat.position, state.seat.rotation);
        room->guard.SetLocal(state.seat.Local({state.eyes, {0, 0, 0, 1}, 1.0f}).position * (1.0f - kGuard), {0, 0, 0, 1}, {kGuard, kGuard, kGuard});
        Press(room->gas, built->inside.gas, state.gas);
        Press(room->brake, built->inside.brake, state.brake);
        Shift(state, seconds);
        Spin(state, seconds);
        Paint(state, now);
    }

    void Hide() {
        room.reset();
        built.reset();
        work.reset();
        begun = -10.0;
    }
}
