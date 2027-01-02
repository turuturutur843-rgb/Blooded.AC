#include "CarModel.hpp"
#include "CarBody.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <exception>
#include <optional>
#include <thread>
#include <utility>

namespace BloodedVR {
    using Scene::Depth;
    using Scene::Quaternion;
    using Scene::Vector3;

    namespace {
        constexpr double kRebuild = 0.3;
        constexpr double kRepaint = 0.1;
        constexpr float kUnderFloor = 0.08f;
        constexpr float kFloorStep = 0.05f;
        constexpr float kLowest = 0.7f;
        constexpr float kHighest = 1.3f;
        constexpr float kGuard = 0.8f;
        constexpr float kPedalTurn = 13.0f;
        constexpr int kPower = 12;
        constexpr float kLever = 16.0f;
        constexpr float kPropellerTurn = 1300.0f;
        constexpr float kRotorTurn = 900.0f;
        constexpr float kBlurred = 0.2f;
        constexpr float kDegrees = 57.29578f;

        struct Work {
            CarModel::Design design;
            CarCabin::Inside inside;
            CarBody::Outside outside;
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

        struct Shell {
            explicit Shell(Scene::Holder& holder) : body(holder, Depth::Solid, 0), marks(holder, Depth::Decal, 2), windows(holder, false, 5) {
                for (auto& wheel : wheels) wheel.emplace(holder, Depth::Solid, 1);
            }

            bool Alive() const {
                return body.Alive() && marks.Alive() && windows.Alive() && std::all_of(wheels.begin(), wheels.end(), [](const auto& wheel) { return wheel->Alive(); });
            }

            Scene::Surface body;
            Scene::Surface marks;
            Scene::Surface windows;
            std::array<std::optional<Scene::Surface>, CarBody::kMostWheels> wheels;
        };

        std::shared_ptr<Work> Begin(const CarModel::Design& design) {
            auto made = std::make_shared<Work>();
            made->design = design;
            std::thread([made] {
                try {
                    made->inside = CarCabin::Build(made->design.kind, made->design.accent, made->design.fit);
                    if (made->design.fit.bodied) made->outside = CarBody::Build(made->design.kind, made->design.accent, made->design.fit);
                } catch (const std::exception&) {
                    made->inside = {};
                    made->outside = {};
                }
                made->done.store(true, std::memory_order_release);
            }).detach();
            return made;
        }

        void Press(Scene::Surface& pedal, const CarCabin::Part& part, float share) {
            const Vector3 hinge(0.0f, 0.27f, 0.03f);
            const Quaternion turn = Scene::Euler(-kPedalTurn * std::clamp(share, 0.0f, 1.0f), 0.0f, 0.0f);
            pedal.SetLocal(Vector3(part.at[0], part.at[1], part.at[2]) + hinge - Scene::Turn(turn, hinge), turn, {1, 1, 1});
        }
    }

    struct CarModel::Parts {
        std::shared_ptr<Work> work;
        std::shared_ptr<Work> built;
        std::unique_ptr<Room> room;
        std::unique_ptr<Shell> shell;
        CarShape::Dial dial;
        std::array<float, 2> lean{};
        float turned = 0.0f;
        float rolled = 0.0f;
        int power = 0;
        double begun = -10.0;
        double painted = -10.0;
        bool outside = false;

        void Make(bool world) {
            room = std::make_unique<Room>();
            outside = world;
            if (world) room->holder.Detach();
            else room->holder.AttachView();
        }

        void Fill() {
            const CarCabin::Inside& inside = built->inside;
            const bool cabin = built->design.cabin;
            const Canvas::Mesh none;
            room->body.Draw(cabin ? inside.body : none);
            room->marks.Draw(cabin ? inside.marks : none);
            room->glass.Draw(cabin ? inside.glass : none);
            room->stick.Draw(cabin ? inside.stick.mesh : none);
            room->gas.Draw(cabin ? inside.gas.mesh : none);
            room->brake.Draw(cabin ? inside.brake.mesh : none);
            room->guard.Draw(cabin && Scene::SolidShapes() ? inside.guard : none);
            room->blades.Draw(inside.blades);
            room->haze.Draw(inside.haze);
            room->screen.SetActive(cabin && inside.screen);
            painted = -10.0;
            if (!built->design.fit.bodied) {
                shell.reset();
                return;
            }
            if (!shell) shell = std::make_unique<Shell>(room->holder);
            const CarBody::Outside& body = built->outside;
            shell->body.Draw(body.body);
            shell->marks.Draw(body.marks);
            shell->windows.Draw(body.windows);
            for (std::size_t i = 0; i < shell->wheels.size(); ++i) shell->wheels[i]->Draw(i < body.hubs.size() ? body.wheel : none);
        }

        void Shift(const Moves& moves, float seconds) {
            const std::array<float, 2> target = moves.dial.air ? std::array<float, 2>{0.0f, kLever * (moves.power * 2.0f - 1.0f)} : CarCabin::Lever(built->design.kind, moves.shifting ? 0 : moves.dial.gear);
            const float share = 1.0f - std::exp(-18.0f * seconds);
            for (std::size_t i = 0; i < lean.size(); ++i) lean[i] += (target[i] - lean[i]) * share;
            const CarCabin::Part& stick = built->inside.stick;
            room->stick.SetLocal({stick.at[0], stick.at[1], stick.at[2]}, Scene::Euler(lean[1], 0.0f, -lean[0]), {1, 1, 1});
        }

        void Spin(const Moves& moves, float seconds) {
            const CarCabin::Inside& inside = built->inside;
            if (inside.blades.triangles.empty()) return;
            turned = std::fmod(turned + (inside.upright ? kRotorTurn : kPropellerTurn) * moves.spin * seconds, 360.0f);
            const Quaternion turn = inside.upright ? Scene::Euler(0.0f, turned, 0.0f) : Scene::Euler(0.0f, 0.0f, -turned);
            const Vector3 hub(inside.hub[0], inside.hub[1], inside.hub[2]);
            room->blades.SetActive(inside.upright || moves.spin < kBlurred);
            room->haze.SetActive(moves.spin >= kBlurred);
            room->blades.SetLocal(hub, turn, {1, 1, 1});
            room->haze.SetLocal(hub, turn, {1, 1, 1});
        }

        void Roll(const Moves& moves, float seconds) {
            const CarBody::Outside& body = built->outside;
            if (body.hubs.empty()) return;
            const float first = body.hubs.front().radius;
            if (!body.legs) rolled = std::fmod(rolled + moves.speed / std::max(first, 0.1f) * kDegrees * seconds, 360.0f);
            for (std::size_t i = 0; i < shell->wheels.size() && i < body.hubs.size(); ++i) {
                const CarBody::Hub& hub = body.hubs[i];
                const float size = hub.radius / first;
                const Quaternion turn = Scene::Euler(0.0f, hub.steers ? moves.steer : 0.0f, 0.0f) * Scene::Euler(rolled, 0.0f, 0.0f);
                shell->wheels[i]->SetActive(!body.legs || !moves.flying);
                shell->wheels[i]->SetLocal({hub.at[0], hub.at[1], hub.at[2]}, turn, {size, size, size});
            }
        }

        void Paint(const Moves& moves, double now) {
            if (!built->design.cabin || !built->inside.screen || now - painted < kRepaint) return;
            const int strength = std::clamp(static_cast<int>(std::lround((moves.dial.air ? moves.power : moves.gas) * static_cast<float>(kPower))), 0, kPower);
            if (painted > 0.0 && moves.dial == dial && strength == power) return;
            painted = now;
            dial = moves.dial;
            power = strength;
            room->screen.Draw(CarCabin::Screen(dial, power, built->design.accent, built->design.fit));
        }
    };

    CarModel::CarModel() : parts(std::make_unique<Parts>()) {}
    CarModel::~CarModel() = default;

    float CarModel::Floor(int kind, bool bodied, float height, float before) {
        const float floor = std::clamp(height - (bodied ? CarBody::Under(kind) : kUnderFloor), kLowest, kHighest);
        return std::fabs(floor - before) > kFloorStep * 0.8f ? std::round(floor / kFloorStep) * kFloorStep : before;
    }

    void CarModel::Put(Scene::Holder& holder, bool& outside, const Place& place, const Scene::Pose& pose) {
        if (outside != place.outside) {
            outside = place.outside;
            if (outside) holder.Detach();
            else holder.AttachView();
        }
        holder.SetScale(pose.scale);
        if (outside) holder.SetWorld(pose.position, pose.rotation);
        else holder.SetLocal(pose.position, pose.rotation);
    }

    bool CarModel::Ready() const { return parts->built && parts->room; }

    void CarModel::Show(const Design& design, const Place& place, const Moves& moves, double now, float seconds) {
        Parts& own = *parts;
        if (!own.work && (!own.built || design != own.built->design) && now - own.begun > kRebuild) {
            own.work = Begin(design);
            own.begun = now;
        }
        bool fresh = false;
        if (own.work && own.work->done.load(std::memory_order_acquire)) {
            own.built = std::exchange(own.work, nullptr);
            fresh = true;
        }
        if (!own.built) return;
        if (!own.room || !own.room->Alive() || (own.shell && !own.shell->Alive())) {
            own.shell.reset();
            own.room.reset();
            own.Make(place.outside);
            fresh = true;
        }
        if (fresh) own.Fill();
        Put(own.room->holder, own.outside, place, place.seat);
        own.room->guard.SetActive(!place.outside);
        if (!place.outside) own.room->guard.SetLocal(place.seat.Local({place.eyes, {0, 0, 0, 1}, 1.0f}).position * (1.0f - kGuard), {0, 0, 0, 1}, {kGuard, kGuard, kGuard});
        Press(own.room->gas, own.built->inside.gas, moves.gas);
        Press(own.room->brake, own.built->inside.brake, moves.brake);
        own.Shift(moves, seconds);
        own.Spin(moves, seconds);
        own.Paint(moves, now);
        if (!own.shell) return;
        own.shell->windows.SetActive(place.outside);
        own.Roll(moves, seconds);
    }

    void CarModel::Hide() { parts = std::make_unique<Parts>(); }
}
