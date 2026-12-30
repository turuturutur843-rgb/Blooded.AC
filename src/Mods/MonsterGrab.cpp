#include "MonsterGrab.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace BloodedVR::MonsterGrab {
    using namespace Game;

    namespace {
        constexpr double kGrabTime = 20.0;
        constexpr double kAfterGrab = 3.0;
        constexpr double kFarmerTime = 1.0;
        constexpr double kQuietTime = 5.0;
        constexpr std::size_t kInstigator = 4;

        struct Grabber {
            std::uint32_t id;
            double until;
        };

        Mod* mod = nullptr;
        std::vector<Grabber> grabbers;
        std::uint32_t holder = 0;
        bool held = false;
        double lastGrab = -kQuietTime;
        int installed = 0;

        bool (*oldCapture)(void*, std::int32_t, void*, void*) = nullptr;
        bool (*oldCentipedeCapture)(void*, std::int32_t, void*, void*) = nullptr;
        void (*oldFarmerHold)(void*, void*, float, void*) = nullptr;
        void (*oldCling)(void*, void*, float, void*) = nullptr;
        bool (*oldHeldBy)(void*, void*, float, float, float, float, void*) = nullptr;
        bool (*oldStruggle)(void*, void*, void*, float, void*) = nullptr;
        void (*oldGameRoom)(void*, std::int32_t, std::uint16_t, void*) = nullptr;

        BNM::Class Newer(const char* name) { return {"AnimalCompany.Monsters", name, BNM::Image("AnimalCompany.dll")}; }

        BNM::Class ObjectType() {
            static BNM::Class type("Fusion", "NetworkObject");
            return type;
        }

        bool Stops() { return mod && mod->enabled.load(); }

        bool IsMe(std::int32_t reference) {
            static BNM::Method<std::int32_t> method = NetPlayer::Type().GetMethod("get_playerRef", 0);
            NetPlayer* local = method.IsValid() ? NetPlayer::Local() : nullptr;
            return local && method[local]() == reference;
        }

        std::uint32_t Id(void* part) {
            static BNM::Method<std::uint32_t> method = ObjectType().GetMethod("get_Id", 0);
            auto* component = static_cast<::Component*>(part);
            if (!method.IsValid() || !component || !component->Alive()) return 0;
            ::Component* object = component->GetComponentInParent(ObjectType().GetMonoType(), true);
            return object && object->Alive() ? method[object]() : 0;
        }

        void Watch(std::uint32_t id, double seconds) {
            const double now = Runtime::Now();
            std::erase_if(grabbers, [&](const Grabber& grabber) { return grabber.id == id || grabber.until <= now; });
            if (id != 0) grabbers.push_back({id, now + seconds});
        }

        bool Busy() {
            const double now = Runtime::Now();
            return std::any_of(grabbers.begin(), grabbers.end(), [&](const Grabber& grabber) { return grabber.until > now; });
        }

        void Tell() {
            const double now = Runtime::Now();
            if (now >= lastGrab + kQuietTime) Runtime::Notify("No Monster Grab", "Stopped a monster from grabbing you");
            lastGrab = now;
        }

        bool FromTube(std::uint32_t id) {
            static BNM::Class type = Find("TubeMonster");
            static BNM::Method<::Component*> find = BNM::Class("Fusion", "NetworkRunner").GetMethod("FindObject", 1);
            if (!type.IsValid() || !find.IsValid()) return false;
            Il2CppObject* runner = NetPlayer::Runner();
            ::Component* object = runner ? find[runner](id) : nullptr;
            return object && object->Alive() && object->GetComponentInChildren(type.GetMonoType(), true);
        }

        bool TargetsMe(void* monster) {
            static BNM::Class type = Newer("MonsterTargeting");
            static BNM::Method<::Component*> primary = type.GetMethod("get_primary", 0);
            if (!primary.IsValid()) return false;
            ::Component* targeting = static_cast<::Component*>(monster)->GetComponentInParent(type.GetMonoType(), true);
            NetPlayer* local = NetPlayer::Local();
            return local && targeting && targeting->Alive() && primary[targeting]() == local;
        }

        bool NewCapture(void* monster, std::int32_t victim, void* point, void* method) {
            if (!Stops()) return oldCapture(monster, victim, point, method);
            Tell();
            return false;
        }

        bool NewCentipedeCapture(void* monster, std::int32_t victim, void* point, void* method) {
            if (!Stops()) return oldCentipedeCapture(monster, victim, point, method);
            Tell();
            return false;
        }

        void NewFarmerHold(void* self, void* grab, float elapsed, void* method) {
            static BNM::Method<std::int32_t> victim = Newer("FarmerGrab").GetMethod("get_n_victim", 0);
            if (!Stops() || !victim.IsValid() || !IsMe(victim[self]())) {
                oldFarmerHold(self, grab, elapsed, method);
                return;
            }
            Watch(Id(self), kFarmerTime);
            Tell();
        }

        void NewCling(void* self, void* attach, float delta, void* method) {
            if (!Stops() || !TargetsMe(self)) {
                oldCling(self, attach, delta, method);
                return;
            }
            Tell();
        }

        bool NewHeldBy(void* controller, void* grabber, float x, float y, float z, float reach, void* method) {
            if (!oldHeldBy(controller, grabber, x, y, z, reach, method)) return false;
            if (!Stops()) return true;
            Tell();
            return false;
        }

        bool NewStruggle(void* self, void* controller, void* form, float delta, void* method) {
            return oldStruggle(self, controller, form, delta, method) || Stops();
        }

        void NewGameRoom(void* self, std::int32_t who, std::uint16_t place, void* method) {
            static BNM::Field<bool> fromNetwork = BNM::Class("Fusion", "NetworkBehaviourUtils").GetField("InvokeRpc");
            if (!Stops() || !Busy() || !fromNetwork.IsValid() || !IsMe(who)) {
                oldGameRoom(self, who, place, method);
                return;
            }
            fromNetwork.Set(false);
        }

        template <typename... Values>
        bool Release(::Component* part, bool above, const char* name, Values... values) {
            const BNM::Class type = Newer(name);
            BNM::Method<void> method = type.GetMethod("ReleaseLocal", static_cast<int>(sizeof...(values)));
            if (!method.IsValid()) return false;
            ::Component* grab = above ? part->GetComponentInParent(type.GetMonoType(), true) : part->GetComponentInChildren(type.GetMonoType(), true);
            if (!grab || !grab->Alive()) return false;
            method[grab](values...);
            return true;
        }

        void BreakFree() {
            static BNM::Method<bool> captured = Newer("VictimPresentation").GetMethod("get_isCaptured", 0);
            static BNM::Method<::Component*> captor = Newer("VictimPresentation").GetMethod("get_captor", 0);
            static BNM::Class type = Find("PlayerController");
            static BNM::Method<::Component*> instance = type.GetMethod("get_instance", 0);
            static BNM::Method<::Component*> attached = type.GetMethod("get_attachedTransform", 0);
            static BNM::Method<void> attach = type.GetMethod("AttachToTransform", 4);

            if (captured.IsValid() && captor.IsValid() && captured()) {
                ::Component* monster = captor();
                if (monster && monster->Alive()) {
                    Release(monster, false, "DactylSnatch", Vector3(0.0f, 0.0f, 0.0f));
                    Release(monster, false, "TigerClawReel", Vector3(0.0f, 0.0f, 0.0f));
                }
            }
            if (!instance.IsValid() || !attached.IsValid() || !attach.IsValid()) return;
            ::Component* controller = instance();
            if (!controller || !controller->Alive()) return;
            ::Component* place = attached[controller]();
            if (!place || !place->Alive()) {
                held = false;
                return;
            }
            if (Release(place, true, "CentipedeKill") || Release(place, true, "FarmerGrab", false) || !held) return;
            attach[controller](false, static_cast<::Transform*>(nullptr), false, Vector3(0.0f, 0.0f, 0.0f));
            held = false;
            Watch(holder, kGrabTime);
            Tell();
        }

        template <typename Replacement, typename Original>
        void Hook(BNM::Class type, const char* name, int parameters, Replacement replacement, Original& original) {
            if (!type.IsValid()) return;
            const auto method = type.GetMethod(name, parameters);
            if (method.IsValid()) BNM::BasicHook(method, replacement, original);
            if (original) ++installed;
        }
    }

    bool Refuse(bool attach, void* part) {
        held = attach;
        if (attach) holder = Id(part);
        if (!Stops()) return false;
        if (!attach) {
            const double last = Runtime::Now() + kAfterGrab;
            for (Grabber& grabber : grabbers) grabber.until = std::min(grabber.until, last);
            return false;
        }
        held = false;
        Watch(holder, kGrabTime);
        Tell();
        return true;
    }

    bool StopsHit(const void* source) {
        if (!Stops() || !source) return false;
        std::uint32_t id = 0;
        std::memcpy(&id, static_cast<const std::byte*>(source) + kInstigator, sizeof id);
        if (id == 0) return false;
        const double now = Runtime::Now();
        return std::any_of(grabbers.begin(), grabbers.end(), [&](const Grabber& grabber) { return grabber.id == id && grabber.until > now; }) || FromTube(id);
    }

    bool StopsPush() { return Stops() && Busy(); }

    void Register() {
        mod = &Registry::AddToggle(Category::kMonsters, "No Monster Grab", "Monsters can't grab, eat or cling to you", BreakFree);
        mod->supported = [] { return installed > 0; };
    }

    void InstallHooks() {
        Hook(Newer("VictimPresentation"), "Capture", 3, NewCapture, oldCapture);
        Hook(Newer("CentipedeVictimDev"), "Capture", 3, NewCentipedeCapture, oldCentipedeCapture);
        Hook(Newer("FarmerGrab"), "UpdateLocalHold", 2, NewFarmerHold, oldFarmerHold);
        Hook(Newer("MonsterAttach"), "Cling", 2, NewCling, oldCling);
        Hook(Find("PlayerMonsterGrabbed"), "CanBeHeldBy", 4, NewHeldBy, oldHeldBy);
        Hook(Find("PlayerMonsterStruggle"), "Tick", 3, NewStruggle, oldStruggle);
        Hook(Find("RingmasterGameRoomController"), "RPC_TeleportPlayer", 2, NewGameRoom, oldGameRoom);
    }
}
