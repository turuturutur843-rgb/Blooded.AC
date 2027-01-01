#include "WaterStream.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Fire.hpp"
#include "Hurt.hpp"
#include "Motion.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Swarm.hpp"
#include "WaterPump.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace BloodedVR::WaterStream {
    using namespace Game;
    using WaterShapes::Drop;

    namespace {
        constexpr float kPerSecond = 34.0f;
        constexpr float kStart = 0.25f;
        constexpr float kWide = 1.4f;
        constexpr float kFastest = 14.0f;
        constexpr float kSteep = -0.35f;
        constexpr std::size_t kMostItems = 12;

        struct Jet {
            bool left = false;
            bool on = false;
            WaterPump::Tap tap;
            Drop path;
            WaterPump::Landing end;
            Pace look;
            Pace buzz;
        };

        struct Spot {
            Vector3 position;
            Vector3 flow;
            float away = 1000.0f;
        };

        std::array<Jet, 2> jets{Jet{true}, Jet{false}};
        Swarm carried;
        Pace collect;
        Pace hit;
        Pace cool;

        Spot Closest(Vector3 position) {
            constexpr float kStep = 0.06f;
            Spot best;
            for (const Jet& jet : jets) {
                if (!jet.on) continue;
                for (float time = 0.0f; time <= jet.path.time; time += kStep) {
                    const Vector3 at = jet.path.At(time);
                    const float away = Vector3::Distance(at, position);
                    if (away < best.away) best = {at, jet.path.SpeedAt(time), away};
                }
            }
            return best;
        }

        void Push(Vector3 aim) {
            const float push = Options::streamPush.Float();
            if (push <= 0.0f || (aim.y > kSteep && Grounded())) return;
            const Vector3 back = aim * -1.0f;
            if (Vector3::Dot(Velocity(), back) < kFastest) AddVelocity(back * (push * DeltaTime()));
        }

        void Spray(Jet& jet) {
            ::Transform* hand = Hand(jet.left);
            const Vector3 aim = hand->GetForward();
            jet.path.from = hand->GetPosition() + aim * (kStart * Cast::BodyScale());
            jet.path.speed = aim * Options::streamSpeed.Float();
            if (!WaterPump::Ready()) return;
            if (jet.look.Due(0.1)) {
                jet.path.time = WaterShapes::kLongest;
                jet.end = WaterPump::Trace(jet.path);
                jet.path.time = jet.end.time;
            }
            for (int left = jet.tap.Take(kPerSecond); left > 0; --left) WaterPump::Send(jet.path);
            if (jet.buzz.Due(0.1)) Scene::Vibrate(jet.left, 0.2f, 0.06f);
            Push(aim);
        }

        void Carry() {
            if (collect.Due(0.4)) {
                for (const Jet& jet : jets) {
                    if (!jet.on) continue;
                    const Vector3 middle = (jet.path.from + jet.end.point) * 0.5f;
                    const float range = Vector3::Distance(jet.path.from, jet.end.point) * 0.5f + 2.0f;
                    carried.Collect(middle, range, kMostItems, [](::Component* item) { return Closest(item->GetTransform()->GetPosition()).away > kWide; });
                }
            }
            carried.Keep([](Vector3 position) { return Closest(position).away < kWide * 1.3f; });
            carried.Move([](Vector3 position) {
                const Spot spot = Closest(position);
                const float fast = spot.flow.magnitude();
                const Vector3 flow = fast > kFastest ? spot.flow * (kFastest / fast) : spot.flow;
                return Swarm::MissPlayers(position, flow + (spot.position - position) * 4.0f);
            });
        }

        void Run() {
            bool any = false;
            for (Jet& jet : jets) {
                if (!(jet.left ? input.now.leftTrigger : input.now.rightTrigger)) jet.on = false;
                else if (input.Pressed(jet.left ? &Buttons::leftTrigger : &Buttons::rightTrigger) && Cast::Free(jet.left)) jet.on = true;
                if (!jet.on) continue;
                any = true;
                Spray(jet);
            }
            if (!any) {
                carried.Release();
                return;
            }
            Carry();
            if (hit.Due(0.15)) Hurt::Scan([](NetPlayer*, Vector3 position) { return Closest(position).away < kWide; });
            if (!cool.Due(0.5)) return;
            for (const Jet& jet : jets) if (jet.on && jet.end.hit) Fire::PutOut(jet.end.point, jet.end.point + jet.end.normal, 1.5f);
        }

        void Stop() {
            for (Jet& jet : jets) jet.on = false;
            carried.Release();
            WaterPump::Rest();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kAbilities, "Water Stream", "Hold a trigger to spray water. It carries items, pushes you when you aim down, and puts out fires", Run,
                            [] { WaterPump::Ready(); }, Stop, Cast::kTriggerMods).supported = WaterPump::Supported;
    }
}
