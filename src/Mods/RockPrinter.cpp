#include "RockPrinter.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Gun.hpp"
#include "InstrumentShape.hpp"
#include "Mods.hpp"
#include "Pack.hpp"
#include "RockPlan.hpp"
#include "RockStudio.hpp"
#include "RockWorld.hpp"
#include "Room.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace BloodedVR::RockPrinter {
    using namespace Game;
    using namespace Rock;
    using RockStudio::Made;

    namespace {
        constexpr double kSendGap = 0.25;
        constexpr double kRetryGap = 0.1;
        constexpr double kRound = 0.27;
        constexpr double kLost = 5.0;
        constexpr double kStuck = 8.0;
        constexpr double kWarnAfter = 2.0;
        constexpr double kPatience = 60.0;
        constexpr double kFirstLook = 2.0;
        constexpr double kLastLook = 10.0;
        constexpr int kMostLooks = 5;
        constexpr int kLayersAhead = 3;
        constexpr int kSmallest = 8;
        constexpr std::size_t kMostUndos = 10;
        constexpr std::size_t kLongestName = 24;
        constexpr float kAside = 2.5f;
        constexpr float kBelow = 3.0f;
        constexpr float kSeeThrough = 0.75f;
        const std::string kTitle = "Rock Printer";
        const std::string kUndo = "Undo Print";

        struct Print {
            std::string name;
            std::string code;
            std::shared_ptr<World> world;
            std::vector<std::uint8_t> want;
            std::vector<std::uint8_t> before;
            Cell up;
        };

        struct Work {
            Print print;
            Job job;
            bool undo = false;
            bool finished = false;
            bool warned = false;
            bool clean = false;
            int looks = 0;
            double next = 0.0;
            double seen = 0.0;
            double moved = 0.0;
            double held = 0.0;
            double look = 0.0;
        };

        class Hologram {
        public:
            void Show(const Frame& frame, const Box& box, const std::shared_ptr<const Made>& made, bool ready) {
                if (!holder || !holder->Alive() || !surface->Alive()) {
                    surface.reset();
                    holder = std::make_unique<Scene::Holder>(false);
                    surface = std::make_unique<Scene::Surface>(*holder, true);
                    surface->SetLocal({0.0f, 0.0f, 0.0f}, Quaternion(0.0f, 0.0f, 0.0f, 1.0f), {1.0f, 1.0f, 1.0f});
                    drawn.reset();
                }
                if (drawn != made || drawnReady != ready) surface->Draw(Mesh(made->skin, ready ? ThemeColour() : Color(1.0f, 0.25f, 0.2f, 1.0f)));
                drawn = made;
                drawnReady = ready;
                holder->SetWorld(frame.At(box.corner), Instruments::Facing(frame.Toward(box.facing.front) * -1.0f, frame.Toward(box.facing.up)));
                holder->SetScale(frame.Block());
                holder->SetActive(true);
            }

            void Hide() {
                if (holder && holder->Alive()) holder->SetActive(false);
            }

        private:
            static Canvas::Mesh Mesh(const Skin& skin, Color colour) {
                Canvas::Mesh mesh;
                const auto& white = Pack::LoadFont().white;
                for (std::size_t i = 0; i < skin.points.size(); ++i) {
                    const float light = 0.3f + 0.7f * skin.light[i];
                    mesh.positions.insert(mesh.positions.end(), {skin.points[i][0], skin.points[i][1], -skin.points[i][2]});
                    mesh.uvs.insert(mesh.uvs.end(), {white[0], white[1]});
                    mesh.colours.insert(mesh.colours.end(), {colour.r * light, colour.g * light, colour.b * light, kSeeThrough});
                }
                for (const auto& [a, b, c, d] : skin.faces) mesh.triangles.insert(mesh.triangles.end(), {a, b, c, a, c, d});
                return mesh;
            }

            std::unique_ptr<Scene::Holder> holder;
            std::unique_ptr<Scene::Surface> surface;
            std::shared_ptr<const Made> drawn;
            bool drawnReady = false;
        };

        Gun gun;
        Hologram hologram;
        std::shared_ptr<World> aimed;
        std::shared_ptr<const Made> made;
        std::shared_ptr<World> asteroid;
        std::shared_ptr<const RockStudio::Site> site;
        Box box;
        Surface side = Surface::Free;
        std::optional<Work> work;
        std::deque<Print> history;

        void Say(const std::string& text) { Runtime::Notify(kTitle, text); }

        std::string Short(const std::string& name) { return name.size() > kLongestName ? name.substr(0, kLongestName - 3) + "..." : name; }

        std::string Problem(State state) {
            switch (state) {
                case State::Far: return "Go closer, you need to be within 30 meters of the rock";
                case State::Loading: return "The game is still loading this rock, try again in a moment";
                case State::Locked: return "The game keeps this rock locked, try another one";
                case State::Gone: return "That rock is gone";
                default: return "";
            }
        }

        std::function<bool(const Cell&)> SomebodyNear(const World& world) {
            struct Person {
                Vector3 head;
                float scale;
            };
            std::vector<Person> people{{player->Head()->GetPosition(), player->Scale()}};
            for (NetPlayer* other : Mods::OtherPlayers()) {
                ::Transform* head = other->Part("head");
                if (head && head->Alive()) people.push_back({head->GetPosition(), other->Scale().value_or(1.0f)});
            }
            return [people, frame = world.Place()](const Cell& cell) {
                const Vector3 centre = frame.At(cell);
                return std::any_of(people.begin(), people.end(), [&](const Person& person) {
                    const Vector3 away = centre - person.head;
                    return std::hypot(away.x, away.z) < kAside * person.scale + frame.Block() && away.y > -kBelow * person.scale - frame.Block();
                });
            };
        }

        int MostAtOnce() {
            constexpr int most[] = {96, 256, 512};
            return most[Options::rockSpeed.Int()];
        }

        std::shared_ptr<const RockStudio::Site> SiteOf(const std::shared_ptr<World>& world, const Facing& facing) {
            if (asteroid == world && site && site->facing == facing) return site;
            asteroid = world;
            site = std::make_shared<const RockStudio::Site>(RockStudio::Site{world->Shape(), facing, world->Core()});
            return site;
        }

        RockStudio::Order Wish(const std::shared_ptr<World>& world, const Facing& facing) {
            RockStudio::Order order;
            order.name = RockStudio::Picked();
            const bool text = order.name == RockStudio::kText;
            if (text) order.text = RockStudio::Text();
            if (text) order.thickness = Options::rockLetters.Int();
            else order.turn = Options::rockTurn.Int();
            const Rock::Room reach = Reach(world->Shape(), facing);
            if (side == Surface::Free) {
                const auto part = [](int length) { return std::max(kSmallest, length * Options::rockFill.Int() / 100); };
                order.room = {part(reach.width), part(reach.height), part(reach.depth)};
                order.asteroid = SiteOf(world, facing);
            } else {
                const int size = Options::rockSize.Int();
                order.room = {std::min(text ? size * 3 : size, reach.width), std::min(size, reach.height), std::min(size, reach.depth)};
            }
            return order;
        }

        void Preview(const RaycastHit& hit) {
            if (!aimed || !aimed->Holds(hit)) aimed = World::Find(hit);
            made.reset();
            if (!aimed) {
                hologram.Hide();
                return;
            }
            const Frame& frame = aimed->Place();
            side = aimed->Floating() && Options::rockReplace.On() ? Surface::Free : Surface::Floor;
            const Cell size = aimed->Shape().Size();
            const Vector3 middle = side == Surface::Free ? frame.At({size.x / 2, size.y / 2, size.z / 2}) : hit.point;
            const Facing facing = Face(frame, player->Head()->GetPosition() - middle, hit.normal, side);
            made = RockStudio::Make(Wish(aimed, facing));
            if (!made || !made->problem.empty()) {
                hologram.Hide();
                return;
            }
            box = side == Surface::Free ? made->box : Place(aimed->Shape(), facing, made->blocks.size, frame.Near(hit.point - hit.normal * (frame.Block() * 0.5f)), side);
            hologram.Show(frame, box, made, aimed->Check() == State::Ready);
        }

        void Begin(Print print, Job job, bool undo) {
            const double now = Runtime::Now();
            work.emplace(Work{std::move(print), std::move(job), undo});
            work->seen = now;
            work->moved = now;
        }

        void Shoot() {
            if (work && !work->finished) return Say("Still printing. Undo Print stops it");
            if (!aimed) return Say("Aim at real rock: an asteroid or the rock in the mines");
            const std::string problem = Problem(aimed->Check());
            if (!problem.empty()) return Say(problem);
            if (!made) return Say("Still making the shape, try again in a second");
            if (!made->problem.empty()) return Say(made->problem);
            const Grid& grid = aimed->Shape();
            Print print{made->order.name == RockStudio::kText ? "Your text" : Short(made->order.name), BloodedVR::Room::Code(), aimed, {}, aimed->Read(), box.facing.up};
            print.want = Carve(grid, made->blocks, box, side, side == Surface::Free ? Clear::Everything : Clear::Around);
            Job job(grid, print.want, print.up);
            job.Check(print.before);
            if (job.Left() == 0) return Say("That is already printed here");
            const int time = std::max(1, static_cast<int>(std::lround(Duration(grid, job, MostAtOnce(), kLayersAhead, kRound))));
            Say("Printing " + print.name + ", about " + std::to_string(time) + " seconds");
            history.push_back(print);
            if (history.size() > kMostUndos) history.pop_front();
            Begin(std::move(print), std::move(job), false);
        }

        void Aim() {
            bool pressed = false;
            gun.Tick(-1.0f, [&](const RaycastHit&) { pressed = true; });
            const RaycastHit* hit = gun.Target();
            if (!hit) return hologram.Hide();
            Preview(*hit);
            if (pressed) Shoot();
        }

        void PutAway() {
            gun.Hide();
            hologram.Hide();
            aimed.reset();
            made.reset();
            asteroid.reset();
            site.reset();
        }

        void Undo() {
            const bool busy = work && !work->finished;
            if (busy && work->undo) return Runtime::Notify(kUndo, "The old rock is already coming back");
            const std::string code = BloodedVR::Room::Code();
            State state = State::Gone;
            while (!history.empty()) {
                state = history.back().code == code ? history.back().world->Check() : State::Gone;
                if (state != State::Gone) break;
                history.pop_back();
            }
            if (history.empty()) return Runtime::Notify(kUndo, "There is nothing to undo");
            if (state != State::Ready) return Runtime::Notify(kUndo, Problem(state));
            Print print = std::move(history.back());
            history.pop_back();
            Job job(print.world->Shape(), Restore(print.want, print.before), print.up * -1);
            job.Check(print.world->Read());
            Runtime::Notify(kUndo, "Putting the old rock back");
            Begin(std::move(print), std::move(job), true);
        }

        void Stop(const std::string& why) {
            if (work->undo && !work->finished) history.push_back(std::move(work->print));
            if (!work->finished) Say(why);
            work.reset();
        }

        void Finish(double now) {
            if (!work->finished) {
                work->finished = true;
                Say(work->undo ? "The old rock is back" : work->print.name + " is done, everyone near it can see it");
            }
            if (work->look == 0.0) work->look = now + (work->clean ? kLastLook : kFirstLook);
            if (now < work->look) return;
            work->look = 0.0;
            if (++work->looks > kMostLooks) return work.reset();
            work->job.Check(work->print.world->Read());
            if (work->job.Left() > 0) work->clean = false;
            else if (work->clean) work.reset();
            else work->clean = true;
        }

        void Wait(double now) {
            if (work->finished) return work.reset();
            if (work->held == 0.0) work->held = now;
            work->moved = now;
            if (now - work->held > kWarnAfter && !work->warned) {
                work->warned = true;
                Say("Step back, the last part waits until nobody is near it");
            }
            if (now - work->held < kPatience) return;
            Stop("Stopped, somebody is too close. Print again to finish it");
        }

        void Step() {
            const double now = Runtime::Now();
            if (now < work->next) return;
            work->next = now + kRetryGap;
            World& world = *work->print.world;
            const State state = world.Check();
            if (state == State::Gone) return Stop(Problem(state));
            if (state != State::Ready) {
                if (now - work->seen > kLost) Stop(state == State::Far ? "Stopped, you are too far away from the rock" : "Stopped, the game is not sharing this rock now");
                return;
            }
            work->seen = now;
            if (work->job.Left() == 0) return Finish(now);
            const auto near = SomebodyNear(world);
            const std::vector<Change> changes = work->job.Next(world.Space(), MostAtOnce(), kLayersAhead, near);
            if (!changes.empty()) {
                world.Apply(changes);
                work->next = now + kSendGap;
                work->moved = now;
                work->held = 0.0;
                return;
            }
            if (work->job.Held(near)) return Wait(now);
            work->held = 0.0;
            if (now - work->moved > kStuck) Stop("The game stopped sending the rock, print again to finish it");
        }
    }

    void Tick() {
        static bool looked = false;
        if (!looked) {
            looked = true;
            RockStudio::Reload();
        }
        if (!work) return;
        try {
            Step();
        } catch (const std::exception& error) {
            work.reset();
            Runtime::Notify("Rock Printer stopped", error.what());
        }
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kRock, kTitle, "Grip to aim at an asteroid or mine rock, trigger prints. Everyone sees it", Aim, {}, PutAway, kGunNames).supported = World::Supported;
        AddButton(Category::kRock, kUndo, "Puts the old rock back, also stops a print", Undo).supported = World::Supported;
    }
}
