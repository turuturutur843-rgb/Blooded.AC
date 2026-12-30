#include "WaterDragon.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "FigureMoves.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "Splash.hpp"
#include "Strike.hpp"
#include "WaterPump.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <optional>

namespace BloodedVR::WaterDragon {
    using namespace Game;
    using namespace WaterShapes;

    namespace {
        constexpr const char* kTitle = "Water Dragon";
        constexpr const char* kHeadItem = "item_cardboard_dragon_head";
        constexpr const char* kBodyItem = "item_cardboard_dragon_body";
        constexpr int kBlue = 160;
        constexpr int kStrong = 127;
        constexpr int kRoar = 323;
        constexpr int kWaterSound = 587;
        constexpr float kSize = 0.6f;
        constexpr float kGap = 0.8f;
        constexpr float kNeck = 1.15f;
        constexpr float kBead = 0.1f;
        constexpr float kSpeed = 14.0f;
        constexpr float kRiseRadius = 1.6f;
        constexpr float kRiseHeight = 5.0f;
        constexpr float kLook = 45.0f;
        constexpr float kTouch = 1.4f;
        constexpr double kRiseTime = 1.8;
        constexpr double kLongestDive = 5.0;
        constexpr std::size_t kBodies = 8;
        constexpr std::size_t kBeads = 100;

        enum class Phase { Off, Rising, Diving, Ending };

        struct Piece {
            Cast::Summon item;
            Vector3 position;
            bool gone = false;
        };

        Phase phase = Phase::Off;
        Piece head;
        std::array<Piece, kBodies> bodies;
        std::deque<Vector3> trail;
        WaterPump::Tap tap;
        Pace build;
        Pace look;
        Pace hit;
        Pace noise;
        Vector3 centre;
        Vector3 tip;
        Vector3 way;
        Vector3 target;
        float ground = 0.0f;
        float top = 0.0f;
        float spun = 0.0f;
        float shift = 0.0f;
        double changed = 0.0;
        int index = 0;

        void Become(Phase next) {
            phase = next;
            changed = Runtime::Now();
        }

        void Close() {
            head.item.Remove();
            for (Piece& body : bodies) body.item.Remove();
            trail.clear();
            phase = Phase::Off;
        }

        void Lay(Vector3 from, Vector3 direction) {
            trail.clear();
            for (std::size_t i = 0; i < kBeads; ++i) trail.push_back(from + direction * (kBead * static_cast<float>(i)));
        }

        void Advance(Vector3 next) {
            const Vector3 step = next - tip;
            if (step.magnitude() > 0.001f) way = Vector3::Normalize(step);
            tip = next;
            while (Vector3::Distance(tip, trail.front()) >= kBead) trail.push_front(trail.front() + Vector3::Normalize(tip - trail.front()) * kBead);
            while (trail.size() > kBeads) trail.pop_back();
        }

        void Show(Piece& piece, const char* id, Vector3 position, Vector3 direction, float size) {
            piece.position = position;
            if (piece.gone) return;
            if (Others::Nearest(position) < kTouch) {
                piece.item.Remove();
                piece.gone = true;
                return;
            }
            if (!piece.item.prop.Alive() && !build.Due(0.04)) return;
            if (piece.item.Have(id, position, kBlue, kStrong, size)) piece.item.prop.Move(position, Scene::Look(direction));
        }

        void Draw() {
            if (phase != Phase::Ending) Show(head, kHeadItem, tip, way, kSize);
            for (std::size_t i = 0; i < kBodies; ++i) {
                constexpr float kTail[] = {0.5f, 0.42f, 0.34f};
                const float back = kNeck + kGap * static_cast<float>(i) - shift;
                Piece& body = bodies[i];
                if (back <= 0.0f) {
                    body.item.Remove();
                    body.gone = true;
                    continue;
                }
                const std::size_t bead = std::min(static_cast<std::size_t>(back / kBead), trail.size() - 3);
                const Vector3 path = trail[bead > 2 ? bead - 2 : 0] - trail[bead + 2];
                Show(body, kBodyItem, trail[bead], path.magnitude() > 0.01f ? Vector3::Normalize(path) : way, i + 3 < kBodies ? kSize : kTail[i + 3 - kBodies]);
            }
        }

        void Drip() {
            if (!WaterPump::Ready()) return;
            for (int left = tap.Take(30.0f); left > 0; --left) {
                const Piece& piece = bodies[static_cast<std::size_t>(index) % kBodies];
                const Vector3 out = Ball(index++);
                if (piece.gone || piece.position.y < ground) continue;
                Drop drop{piece.position + out * 0.5f, out * 1.5f + way * 3.0f, 0.8f};
                drop.time = WaterPump::Trace(drop).time;
                WaterPump::Send(drop);
            }
        }

        void Rise() {
            const float share = std::min(static_cast<float>((Runtime::Now() - changed) / kRiseTime), 1.0f);
            const float height = ground + 0.2f + (top - ground - 0.2f) * share;
            Advance(Vector3(centre.x, height, centre.z) + Ring(spun + share * 7.0f, kRiseRadius));
            if (share >= 1.0f) Become(Phase::Diving);
        }

        void Finish() {
            Splash::Big(tip, 1.6f, Options::jutsuPower.Float());
            head.item.Remove();
            shift = 0.0f;
            Become(Phase::Ending);
        }

        void Dive() {
            if (look.Due(0.1)) {
                ::Transform* eyes = player->Head();
                RaycastHit seen;
                target = FindWall(eyes->GetPosition(), eyes->GetForward(), seen, kLook) ? seen.point : eyes->GetPosition() + eyes->GetForward() * kLook;
            }
            const Vector3 path = target - tip;
            const float distance = std::max(path.magnitude(), 0.01f);
            const Vector3 turned = way + (path / distance - way) * Follow(5.0f + 20.0f / distance);
            const Vector3 next = turned.magnitude() > 0.05f ? Vector3::Normalize(turned) : path / distance;
            const float step = kSpeed * DeltaTime();
            RaycastHit wall;
            const bool met = distance < 1.6f || FindWall(tip, next, wall, step + 0.8f) || Others::Ahead(tip, next, 2.8f) || Runtime::Now() - changed > kLongestDive;
            if (met) Finish();
            else Advance(tip + next * step);
        }

        std::optional<Vector3> Room(Vector3 here) {
            constexpr float kFar = 3.5f;
            const Vector3 ahead = Figure::Ahead();
            for (const float turn : {0.0f, 0.7f, -0.7f, 1.5f, -1.5f, 3.1f}) {
                const Vector3 path = Spin(kUp, turn) * ahead;
                RaycastHit wall;
                const Vector3 spot = here + path * kFar;
                if (!FindWall(here, path, wall, kFar + 1.0f) && Others::Nearest(spot) > kFar) return spot;
            }
            return std::nullopt;
        }

        void Call() {
            if (phase != Phase::Off) {
                Runtime::Notify(kTitle, "The dragon is already out");
                return;
            }
            const Vector3 here = player->Head()->GetPosition();
            const std::optional<Vector3> spot = Room(here);
            RaycastHit hit;
            centre = spot.value_or(here);
            ground = FindWall(centre, kDown, hit, 6.0f) ? hit.point.y : here.y - 1.2f;
            const float roof = FindWall(centre, kUp, hit, 12.0f) ? hit.point.y - 1.0f : here.y + 12.0f;
            top = std::max(std::min(ground + kRiseHeight, roof), here.y + 0.3f);
            for (Piece& body : bodies) body.gone = false;
            head.gone = false;
            index = 0;
            shift = 0.0f;
            const Vector3 ahead = Figure::Ahead();
            way = spot ? kUp : ahead;
            spun = std::atan2(-ahead.z, -ahead.x);
            tip = spot ? Vector3(centre.x, ground, centre.z) + Ring(spun, kRiseRadius) : Vector3(centre.x, std::max(top, here.y + 1.8f), centre.z);
            Lay(tip, spot ? kDown : kUp);
            target = here + ahead * kLook;
            Become(spot ? Phase::Rising : Phase::Diving);
            PlaySound(kRoar, tip);
            PlaySound(kWaterSound, tip);
        }

        void Run() {
            if (phase == Phase::Rising) Rise();
            else if (phase == Phase::Diving) Dive();
            else {
                shift += kSpeed * DeltaTime();
                if (std::all_of(bodies.begin(), bodies.end(), [](const Piece& body) { return body.gone; })) {
                    Close();
                    return;
                }
            }
            Draw();
            Drip();
            if (phase != Phase::Ending && hit.Due(0.15)) Strike::Around(tip, 2.2f);
            if (noise.Due(0.7)) PlaySound(kWaterSound, tip);
        }
    }

    void Tick() {
        if (phase == Phase::Off) return;
        if (NetPlayer::Local()) Run();
        else Close();
    }

    void Register() {
        Registry::AddButton(Category::kJutsus, kTitle, "Calls a dragon out of the ground. It flies where you look and crashes down as a huge splash", Call)
                .supported = [] { return Prop::Supported() && WaterPump::Supported(); };
    }
}
