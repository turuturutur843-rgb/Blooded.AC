#include "GrabLock.hpp"

namespace BloodedVR::GrabLock {
    using namespace Game;

    namespace {
        constexpr const char* kUntil = "_grabLockedUntil";

        BNM::Class ObjectType() {
            static BNM::Class type = Find("GrabbableObject");
            return type;
        }
    }

    bool Supported() { return HasMethod("GrabbableObject", "RPC_LockGrab", 2) && HasMethod("GrabbableObject", "get_isGrabLocked", 0) && HasField("GrabbableObject", kUntil); }

    ::Component* Lockable(::Component* object) {
        if (!object || !object->Alive()) return nullptr;
        ::Component* item = object->GetComponent(ObjectType().GetMonoType());
        if (!item || !item->Alive()) item = object->GetComponentInChildren(ObjectType().GetMonoType(), true);
        return item && item->Alive() ? item : nullptr;
    }

    bool UsedByGame(::Component* item) {
        static BNM::Method<bool> locked = ObjectType().GetMethod("get_isGrabLocked", 0);
        return locked[item]();
    }

    void Lock(::Component* item, float seconds) {
        static BNM::Method<void> lock = ObjectType().GetMethod("RPC_LockGrab", {"seconds", "hide"});
        static BNM::Field<float> until = ObjectType().GetField(kUntil);
        lock[item](seconds, false);
        until[static_cast<void*>(item)].Set(0.0f);
    }
}
