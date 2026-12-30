#include "WaterPump.hpp"
#include "Core.hpp"
#include "ItemMods.hpp"
#include "Motion.hpp"
#include "Prefabs.hpp"
#include "Prop.hpp"
#include "SpawnPace.hpp"
#include "Weapons.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace BloodedVR::WaterPump {
    using namespace Game;

    namespace {
        constexpr const char* kSource = "item_water_massive_super_soaker";
        constexpr float kDepth = 12.0f;
        constexpr float kMostPerSecond = 40.0f;
        constexpr int kMostInAir = 46;
        constexpr double kStillWanted = 0.2;
        constexpr double kKeep = 20.0;
        constexpr double kRetry = 5.0;

        struct Demand {
            float perSecond = 0.0f;
            double time = 0.0;
        };

        std::unordered_map<const Tap*, Demand> demands;
        std::vector<double> inAir;
        Prop source;
        Ref<::Component> gun;
        double lastUse = -1000.0;
        double nextSpawn = 0.0;

        BNM::Class GunType() {
            static BNM::Class type = Find("WaterGun");
            return type;
        }

        ::Component* Gun() { return source.Alive() && source.mine ? gun.Get() : nullptr; }

        void Drain() {
            source.Remove();
            gun.Set(nullptr);
        }

        void MakeHarmless(void* object) {
            static BNM::Field<float> armDistance = GunType().GetField("_minArmDistance");
            static BNM::Field<int> damage = GunType().GetField("_playerDamage");
            static BNM::Field<float> volume = GunType().GetField("_splashVolume");
            armDistance[object].Set(1.0e9f);
            damage[object].Set(0);
            if (volume.IsValid()) volume[object].Set(0.25f);
        }

        void Fetch(Vector3 position) {
            const double now = Runtime::Now();
            if (now < nextSpawn || !SpawnPace::Ready()) return;
            nextSpawn = now + kRetry;
            if (source.Make(kSource, position, 0, 0, -1.0f)) gun.Set(Weapons::Part(source.object.Get(), "WaterGun"));
        }
    }

    int Tap::Take(float perSecond, float atOnce) {
        const double now = Runtime::Now();
        demands[this] = {perSecond, now};
        float wanted = 0.0f;
        for (const auto& [tap, demand] : demands) if (now - demand.time < kStillWanted) wanted += demand.perSecond;
        const float share = wanted > kMostPerSecond ? kMostPerSecond / wanted : 1.0f;
        owed = std::min(owed + perSecond * share * DeltaTime(), atOnce);
        const int count = std::clamp(static_cast<int>(owed), 0, std::max(kMostInAir - static_cast<int>(inAir.size()), 0));
        owed -= static_cast<float>(count);
        return count;
    }

    bool Supported() {
        return HasMethod("WaterGun", "SpawnBullet", 3) && HasMethod("WaterGun", "RPC_FireBullet", 3) && HasField("WaterGun", "_minArmDistance")
                && HasField("WaterGun", "_playerDamage") && ItemMods::CanSpawn() && Prefabs::CanDelete();
    }

    bool Ready() {
        lastUse = Runtime::Now();
        return Gun() != nullptr;
    }

    void Rest() { lastUse = std::min(lastUse, Runtime::Now() - kKeep + 1.0); }

    int Layers() {
        static BNM::Field<int> mask = GunType().GetField("_boltRaycastMask");
        ::Component* object = Gun();
        return object && mask.IsValid() ? mask[static_cast<void*>(object)].Get() : kMapLayers;
    }

    Landing Trace(const Drop& path, int layers) {
        constexpr float kStep = 0.05f;
        for (float time = 0.0f; time < path.time; time += kStep) {
            const Vector3 from = path.At(time);
            const Vector3 way = path.At(time + kStep) - from;
            const float length = way.magnitude();
            RaycastHit hit;
            if (length < 0.001f || !Raycast(from, way / length, hit, length, layers)) continue;
            return {hit.point, hit.normal, time + kStep * hit.distance / length, true};
        }
        return {path.At(path.time), kUp, path.time, false};
    }

    void Send(const Drop& drop) {
        static BNM::Method<int> show = GunType().GetMethod("SpawnBullet", {"origin", "velocity", "flightTime"});
        static BNM::Method<void> share = GunType().GetMethod("RPC_FireBullet", {"origin", "velocity", "flightTime"});
        ::Component* object = Gun();
        if (!object || !std::isfinite(drop.from.sqrMagnitude() + drop.speed.sqrMagnitude() + drop.time)) return;
        const float time = std::clamp(drop.time, 0.05f, WaterShapes::kLongest);
        MakeHarmless(object);
        show[object](drop.from, drop.speed, time);
        share[object](drop.from, drop.speed, time);
        inAir.push_back(Runtime::Now() + time);
    }

    ::Material* Water() {
        static BNM::Field<::GameObject*> bullet = GunType().GetField("_bulletPrefab");
        static BNM::Method<::Material*> shared = ::Renderer::GetClass().GetMethod("get_sharedMaterial", 0);
        ::Component* object = Gun();
        ::GameObject* drop = object && bullet.IsValid() ? bullet[static_cast<void*>(object)].Get() : nullptr;
        ::Component* renderer = drop && drop->Alive() ? drop->GetTransform()->GetComponentInChildren(::Renderer::GetType(), true) : nullptr;
        ::Material* water = renderer && renderer->Alive() && shared.IsValid() ? shared[renderer]() : nullptr;
        return water && water->Alive() ? water : nullptr;
    }

    void Tick() {
        const double now = Runtime::Now();
        std::erase_if(inAir, [now](double ends) { return now >= ends; });
        if (!NetPlayer::Local()) return;
        if (now - lastUse > kKeep) {
            Drain();
            return;
        }
        const Vector3 below = player->Head()->GetPosition() + kDown * kDepth;
        if (source.Alive()) source.Move(below, Quaternion());
        else Fetch(below);
    }
}
