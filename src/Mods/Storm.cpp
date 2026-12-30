#include "Storm.hpp"
#include "Game.hpp"
#include "Pace.hpp"

#include <list>

namespace BloodedVR::Storm {
    using namespace Game;

    namespace {
        std::list<Ref<::GameObject>> woken;
        Pace check;
        bool on = false;

        BNM::Class Type() {
            static BNM::Class type = Find("SeasonalEventManager");
            return type;
        }

        ::Component* Manager() {
            static BNM::Field<::Component*> instance = Type().GetField("instance");
            ::Component* manager = instance.IsValid() ? instance.Get() : nullptr;
            return manager && manager->Alive() ? manager : nullptr;
        }

        void Wake(::Component* manager) {
            constexpr int kMostParents = 3;
            static BNM::Field<::Transform*> rain = Type().GetField("_heavyRainTransform");
            ::Transform* part = rain.IsValid() ? rain[static_cast<void*>(manager)].Get() : nullptr;
            for (int i = 0; i < kMostParents && part && part->Alive(); ++i) {
                ::GameObject* object = part->GetGameObject();
                if (object && !object->GetActiveSelf()) {
                    object->SetActive(true);
                    woken.emplace_back().Set(object);
                }
                part = static_cast<::Transform*>(part->GetParent());
            }
        }

        void Apply(::Component* manager, float intensity) {
            static BNM::Method<void> apply = Type().GetMethod("ApplyRainIntensity", 1);
            if (apply.IsValid()) apply[manager](intensity);
        }
    }

    void Keep() {
        static BNM::Field<bool> raining = Type().GetField("_isHeavyRainActive");
        if (!check.Due(2.0)) return;
        ::Component* manager = Manager();
        if (!manager || !raining.IsValid() || raining[static_cast<void*>(manager)].Get()) return;
        Wake(manager);
        Apply(manager, 1.0f);
        on = true;
    }

    void Stop() {
        static BNM::Method<void> update = Type().GetMethod("UpdateSeasonalEvent", 0);
        check.next = 0.0;
        if (!on) return;
        on = false;
        if (::Component* manager = Manager()) Apply(manager, 0.0f);
        for (Ref<::GameObject>& object : woken) {
            if (::GameObject* found = object.Get()) found->SetActive(false);
            object.Set(nullptr);
        }
        woken.clear();
        if (update.IsValid()) update();
    }
}
