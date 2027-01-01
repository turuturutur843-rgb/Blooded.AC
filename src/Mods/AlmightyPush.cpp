#include "AlmightyPush.hpp"
#include "Blast.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Hurt.hpp"
#include "Loot.hpp"
#include "Motion.hpp"
#include "Pace.hpp"
#include "Scene.hpp"
#include "WaterPlan.hpp"

namespace BloodedVR::AlmightyPush {
    using namespace Game;

    namespace {
        constexpr int kGroundPuff = 68;
        constexpr int kWind = 188;
        constexpr int kImpulse = 91;
        constexpr int kSlap = 619;
        constexpr int kGusts = 4;

        Pace rest;

        void Push() {
            if (!rest.Due(1.0)) return;
            const Vector3 head = player->Head()->GetPosition();
            const float range = Options::jutsuRange.Float() * 1.5f;
            RaycastHit ground;
            PlayEffect(kGroundPuff, FindWall(head, kDown, ground, 4.0f) ? ground.point : head + kDown, Quaternion());
            for (int i = 0; i < kGusts; ++i) {
                const Vector3 way = WaterShapes::Ring(static_cast<float>(i) * 2.0f * WaterShapes::kHalfTurn / kGusts, 1.0f, 0.1f);
                PlayEffect(kWind, head + way * 0.8f, Scene::Look(way));
            }
            PlaySound(kImpulse, head);
            PlaySound(kSlap, head);
            Hurt::AtPoint(head, range);
            Blast::Out(head + kDown * 0.5f, range, Options::jutsuPower.Float());
            for (const bool left : {true, false}) Scene::Vibrate(left, 1.0f, 0.3f);
        }
    }

    void Register() {
        Registry::AddButton(Category::kJutsus, "Almighty Push", "Throws every loose item away from you in all directions at once", Push).supported = Loot::Supported;
    }
}
