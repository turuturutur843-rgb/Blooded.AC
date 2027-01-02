#include "NetObject.hpp"

namespace BloodedVR::NetObject {
    using namespace Game;

    namespace {
        BNM::Class Type() {
            static BNM::Class type("Fusion", "NetworkObject");
            return type;
        }

        BNM::Method<std::uint32_t>& Identity() {
            static BNM::Method<std::uint32_t> method = Type().GetMethod("get_Id", 0);
            return method;
        }

        BNM::Method<::Component*>& Search() {
            static BNM::Method<::Component*> method = BNM::Class("Fusion", "NetworkRunner").GetMethod("FindObject", 1);
            return method;
        }
    }

    bool Supported() { return Type().IsValid() && Identity().IsValid() && Search().IsValid(); }

    std::uint32_t Id(::Component* part) {
        if (!Supported() || !part || !part->Alive()) return 0;
        ::Component* object = part->GetComponentInParent(Type().GetMonoType(), true);
        return object && object->Alive() ? Identity()[object]() : 0;
    }

    ::Component* Find(std::uint32_t id) {
        Il2CppObject* runner = id != 0 && Supported() ? NetPlayer::Runner() : nullptr;
        ::Component* object = runner ? Search()[runner](id) : nullptr;
        return object && object->Alive() ? object : nullptr;
    }

    void Veil::Keep(::Component* object, double now) {
        constexpr double kGap = 0.4;
        if (!object || now < next) return;
        next = now + kGap;
        ::GameObject* holder = object->GetGameObject();
        auto* found = holder ? holder->GetComponentsInChildren(::Renderer::GetType()) : nullptr;
        if (!found) return;
        for (::Component* component : found->ToVector()) {
            auto* renderer = reinterpret_cast<::Renderer*>(component);
            if (!renderer || !renderer->Alive() || !renderer->GetEnabled()) continue;
            renderer->SetEnabled(false);
            hidden.emplace_back().Set(renderer);
        }
    }

    void Veil::Lift() {
        for (Ref<::Renderer>& entry : hidden) {
            if (::Renderer* renderer = entry.Get()) renderer->SetEnabled(true);
            entry.Set(nullptr);
        }
        hidden.clear();
        next = 0.0;
    }
}
