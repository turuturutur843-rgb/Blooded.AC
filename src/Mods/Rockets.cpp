#include "Rockets.hpp"
#include "Monsters.hpp"
#include "Scene.hpp"

#include <cmath>
#include <cstdint>

namespace BloodedVR::Rockets {
    using namespace Game;

    namespace {
        struct Bounds {
            Vector3 centre;
            Vector3 extents;
        };

        BNM::Class MobType() {
            static BNM::Class type = Find("MobController");
            return type;
        }

        BNM::Class RocketType() {
            static BNM::Class type = Find("RPGRocket");
            return type;
        }

        ::Component* RocketOf(::Component* object) {
            ::Component* rocket = RocketType().IsValid() ? object->GetComponentInChildren(RocketType().GetMonoType(), true) : nullptr;
            return rocket && rocket->Alive() ? rocket : nullptr;
        }
    }

    bool Supported() { return MobType().IsValid() && MobType().GetMethod("get_n_health", 0).IsValid() && MobType().GetMethod("get_isDying", 0).IsValid(); }

    bool Living(::Component* monster) {
        static BNM::Method<int> health = MobType().GetMethod("get_n_health", 0);
        static BNM::Method<bool> dying = MobType().GetMethod("get_isDying", 0);
        static BNM::Method<bool> dead = Monsters::NewerType().GetMethod("get_isDead", 0);
        if (!Monsters::Ready(monster)) return false;
        if (Monsters::Newer(monster)) return dead.IsValid() && !dead[monster]();
        return health[monster]() > 0 && !dying[monster]();
    }

    Vector3 Centre(::Component* monster) {
        constexpr float kChest = 0.6f;
        constexpr float kFarthest = 4.0f;
        static const BNM::Class skin("UnityEngine", "SkinnedMeshRenderer");
        static BNM::Method<Bounds> read = ::Renderer::GetClass().GetMethod("get_bounds", 0);
        const Vector3 feet = monster->GetTransform()->GetPosition();
        ::Component* body = skin.IsValid() && read.IsValid() ? monster->GetComponentInChildren(skin.GetMonoType(), false) : nullptr;
        if (body && body->Alive()) {
            const Vector3 centre = read[body]().centre;
            const float away = Vector3::Distance(centre, feet);
            if (std::isfinite(away) && away < kFarthest) return centre;
        }
        return feet + Vector3(0.0f, kChest, 0.0f);
    }

    void Arm(::Component* object) {
        static BNM::Method<void> setup = RocketType().GetMethod("Setup", 3);
        static BNM::Method<std::uint8_t> team = NetPlayer::Type().GetMethod("get_team", 0);
        static BNM::Method<int> own = NetPlayer::Type().GetMethod("get_localPlayerID", 0);
        NetPlayer* local = NetPlayer::Local();
        ::Component* rocket = RocketOf(object);
        if (!local || !rocket || !setup.IsValid() || !team.IsValid() || !own.IsValid()) return;
        setup[rocket](team[local](), own(), std::uint8_t{0});
    }

    void Fly(::Component* object, Vector3 velocity) {
        static BNM::Method<void> turn = ::Rigidbody::GetClass().GetMethod("set_rotation", 1);
        static BNM::Method<void> spin = ::Rigidbody::GetClass().GetMethod("set_angularVelocity", 1);
        auto* body = reinterpret_cast<::Rigidbody*>(object->GetComponentInChildren(::Rigidbody::GetType(), true));
        if (!body || !body->Alive()) return;
        body->SetUseGravity(false);
        body->SetVelocity(velocity);
        if (spin.IsValid()) spin[body](Vector3(0.0f, 0.0f, 0.0f));
        if (turn.IsValid()) turn[body](Scene::Look(Vector3::Normalize(velocity)));
    }

    void Burst(::Component* object) {
        static BNM::Method<void> explode = RocketType().GetMethod("ExplodeInternal", 1);
        ::Component* rocket = RocketOf(object);
        if (rocket && explode.IsValid()) explode[rocket](rocket->GetTransform()->GetPosition());
    }
}
