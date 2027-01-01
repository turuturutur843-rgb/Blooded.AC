#include "Flood.hpp"
#include "Cast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Core.hpp"
#include "Fire.hpp"
#include "Hurt.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Swarm.hpp"
#include "WaterPump.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace BloodedVR::Flood {
    using namespace Game;
    using namespace WaterShapes;

    namespace {
        constexpr float kPerSecond = 40.0f;
        constexpr float kRise = 0.5f;
        constexpr float kWaveTime = 2.4f;
        constexpr float kInner = 1.2f;
        constexpr float kSheet = 60.0f;
        constexpr float kRipple = 15.0f;
        constexpr float kJump = 8.0f;
        constexpr float kLookDown = 40.0f;
        constexpr float kUneven = 1.0f;
        constexpr float kFollow = 1.0f;
        constexpr float kPersonal = 5.0f;
        constexpr int kSmallSplash = 160;
        constexpr int kWaterSounds[] = {588, 590, 587};

        WaterPump::Tap tap;
        Swarm floating;
        Ref<::GameObject> sheet;
        std::array<Vector3, 2> strokes;
        Pace collect;
        Pace hit;
        Pace cool;
        Pace mist;
        Pace look;
        Pace dye;
        Vector3 before;
        float ground = 0.0f;
        float below = 0.0f;
        float deep = 0.0f;
        float roof = 1000.0f;
        double started = 0.0;
        int index = 0;
        int spray = 0;
        bool running = false;
        bool real = false;
        bool swimming = false;

        float Ground(Vector3 head, float otherwise) {
            RaycastHit hit;
            return FindWall(head, kDown, hit, kLookDown) ? hit.point.y : otherwise;
        }

        void Begin(Vector3 head) {
            ground = Ground(head, head.y - 1.2f);
            below = ground;
            deep = 0.0f;
            started = Runtime::Now();
            running = true;
        }

        void Set(::Material* material, const char* name, float value) {
            static BNM::Method<void> method = ::Material::GetClass().GetMethod("SetFloat", {"name", "value"});
            method[material](BNM::CreateMonoString(name), value);
        }

        void SeeThrough(::Material* material) {
            static BNM::Method<void> queue = ::Material::GetClass().GetMethod("set_renderQueue", 1);
            constexpr float kMultiply = 2.0f;
            constexpr int kAfterSolid = 3000;
            Set(material, "_SrcBlend", kMultiply);
            Set(material, "_DstBlend", 0.0f);
            Set(material, "_ZWrite", 0.0f);
            Set(material, "_Cull", 0.0f);
            if (queue.IsValid()) queue[material](kAfterSolid);
        }

        bool UseRealWater(::Renderer* surface) {
            ::Material* water = WaterPump::Water();
            if (!water) return false;
            surface->SetMaterial(water);
            ::Material* own = surface->GetMaterial();
            if (!own) return false;
            Set(own, "_Cull", 0.0f);
            Set(own, "_BumpScale", 0.1f);
            Set(own, "_BumpTile", kSheet / kRipple);
            Set(own, "_DetailNormalScale", 0.2f);
            Set(own, "_DetailNormalTile", 32.0f);
            return true;
        }

        void Show(Vector3 centre) {
            constexpr float kPlaneSize = 10.0f;
            ::GameObject* plane = sheet.Get();
            if (!plane) {
                const float scale = kSheet / kPlaneSize;
                plane = Primitive(::PrimitiveType::Plane, centre, Quaternion(0.0f, 0.0f, 0.0f, 1.0f), Vector3(scale, 1.0f, scale), Color(0.45f, 0.75f, 1.0f, 1.0f), false);
                sheet.Set(plane);
                real = false;
                auto* surface = reinterpret_cast<::Renderer*>(plane->GetComponent(::Renderer::GetType()));
                if (::Material* material = surface ? surface->GetMaterial() : nullptr) SeeThrough(material);
            }
            plane->GetTransform()->SetPosition(Vector3(std::round(centre.x / kRipple) * kRipple, centre.y, std::round(centre.z / kRipple) * kRipple));
            if (real || !dye.Due(0.5)) return;
            auto* surface = reinterpret_cast<::Renderer*>(plane->GetComponent(::Renderer::GetType()));
            real = surface && UseRealWater(surface);
        }

        void Waves(Vector3 centre) {
            if (!WaterPump::Ready()) return;
            const float radius = Options::floodRadius.Float();
            const float wave = std::fmod(static_cast<float>(Runtime::Now() - started) / kWaveTime, 1.0f);
            const float far = kInner + (radius - kInner) * wave;
            for (int left = tap.Take(kPerSecond); left > 0; --left) {
                const Vector3 way = Ring(Share(index++) * 2.0f * kHalfTurn, 1.0f);
                RaycastHit wall;
                if (!FindWall(centre, way, wall, far + 1.0f)) WaterPump::Send(Arc(centre + way * far, centre + way * (far + 0.9f), 0.5f));
            }
        }

        void Mist(Vector3 centre) {
            if (!mist.Due(0.9)) return;
            const float radius = Options::floodRadius.Float();
            const Vector3 way = Ring(OtherShare(spray) * 2.0f * kHalfTurn, 1.0f);
            const Vector3 spot = centre + way * std::max(kPersonal + 0.5f, radius * (0.6f + 0.4f * Share(spray)));
            const int turn = spray++;
            RaycastHit wall;
            if (FindWall(centre, way, wall, Vector3::Distance(spot, centre))) return;
            if (turn % 3 == 0) PlaySound(kWaterSounds[turn / 3 % 3], spot);
            if (Options::floodMist.On() && Others::Nearest(spot) > kPersonal) Cloud::Puff(spot, Color(0.4f, 0.7f, 1.0f, 0.18f));
            else PlayEffect(kSmallSplash, spot, Quaternion());
        }

        void Float(Vector3 centre) {
            const float radius = Options::floodRadius.Float();
            const float time = static_cast<float>(Runtime::Now() - started);
            if (collect.Due(0.5)) {
                floating.Collect(centre, radius, static_cast<std::size_t>(Options::floodCount.Int()),
                                 [centre](::Component* item) { return item->GetTransform()->GetPosition().y > centre.y + 0.2f; });
            }
            floating.Keep([centre, radius](Vector3 position) { return Vector3::Distance(position, centre) < radius + 4.0f; });
            floating.Move([centre, radius, time](Vector3 position) {
                const Vector3 path(position.x - centre.x, 0.0f, position.z - centre.z);
                const float far = std::max(path.magnitude(), 0.01f);
                const Vector3 out = path / far;
                const float wave = 0.08f * std::sin(time * 1.8f + position.x * 1.3f + position.z);
                Vector3 drift = Vector3::Cross(kUp, out) * 0.6f;
                if (far < 1.8f) drift = drift + out * 1.2f;
                if (far > radius) drift = drift + out * -0.8f;
                drift.y = std::clamp((centre.y + wave - position.y) * 3.0f, -2.0f, 2.5f);
                return drift;
            });
        }

        void Swim(Vector3 head, float level) {
            constexpr float kPull = 3.0f;
            constexpr float kFastest = 7.0f;
            constexpr float kWade = 0.8f;
            constexpr float kChest = 0.75f;
            const float scale = Cast::BodyScale();
            const float under = level - (head.y - kChest * scale);
            if (!Options::floodSwim.On() || deep < kWade * scale || under <= 0.0f || player->Climbing()) {
                swimming = false;
                return;
            }
            const float share = std::clamp(under / (0.6f * scale), 0.0f, 1.0f);
            const float delta = DeltaTime();
            Vector3 speed = Velocity();
            speed = speed - player->Gravity() * (share * delta);
            speed.y += (std::clamp(under * 1.5f, 0.0f, 1.6f) - speed.y) * (Follow(3.0f) * share);
            const float drag = 1.0f - std::min(0.8f * share * delta, 1.0f);
            speed.x *= drag;
            speed.z *= drag;
            const Vector3 body = BodyPosition();
            const Vector3 ahead = player->Head()->GetForward();
            for (const bool left : {true, false}) {
                const Vector3 hand = Hand(left)->GetPosition();
                const Vector3 local = hand - body;
                Vector3& last = strokes[left ? 0 : 1];
                Vector3 push = last - local;
                last = local;
                if (!swimming || hand.y > level || push.magnitude() < 0.6f * delta) continue;
                if (Vector3::Dot(push, ahead) < 0.0f && push.y <= 0.0f) push = push * 0.25f;
                if (speed.magnitude() < kFastest) speed = speed + push * kPull;
            }
            swimming = true;
            SetVelocity(speed);
        }

        void Run() {
            const Vector3 head = player->Head()->GetPosition();
            if (!running || Vector3::Distance(before, head) > kJump) Begin(head);
            before = head;
            if (look.Due(0.5)) {
                RaycastHit above;
                roof = FindWall(head, kUp, above, 10.0f) ? above.point.y - 0.35f : head.y + 10.0f;
                below = Ground(head, ground);
            }
            const float delta = DeltaTime();
            if (std::fabs(below - ground) > kUneven) ground += std::clamp(below - ground, -kFollow * delta, kFollow * delta);
            const float wanted = std::clamp(Options::floodHeight.Float(), 0.0f, std::max(roof - ground, 0.2f));
            deep += std::clamp(wanted - deep, -kRise * delta, kRise * delta);
            const float level = ground + deep;
            const Vector3 centre(head.x, level, head.z);
            const float radius = Options::floodRadius.Float();
            Show(centre);
            Waves(centre);
            Mist(centre);
            Float(centre);
            Swim(head, level);
            if (hit.Due(0.3)) {
                Hurt::Scan([centre, radius](NetPlayer*, Vector3 position) {
                    return position.y < centre.y && position.y > ground - 1.0f && Vector3::Distance(Vector3(position.x, centre.y, position.z), centre) < radius;
                });
            }
            if (cool.Due(1.0)) Fire::PutOut(Vector3(head.x, ground, head.z), centre, radius);
        }

        void Stop() {
            running = false;
            swimming = false;
            floating.Release();
            sheet.Destroy();
            WaterPump::Rest();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kAbilities, "Flood", "Water rises around you. Loose items float on it, fires are put out and you can swim", Run,
                            [] {
                                running = false;
                                WaterPump::Ready();
                            }, Stop).supported = WaterPump::Supported;
    }
}
