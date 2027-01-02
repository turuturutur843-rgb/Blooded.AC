#include "RoomHost.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Mods.hpp"
#include "Room.hpp"

#include <android/log.h>

#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>

namespace BloodedVR::RoomHost {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Room";
        constexpr const char* kTag = "BLOODED.AC";
        constexpr double kLookTime = 1.0;
        constexpr double kAnswerTime = 6.0;
        constexpr double kAskTime = 5.0;

        struct Change {
            bool open;
            double until;
        };

        struct Heir {
            int number;
            std::string name;
            double until;
        };

        std::mutex lock;
        Status now;
        std::optional<Heir> asked;
        std::optional<Heir> heir;
        std::optional<Change> change;
        double nextLook = 0.0;
        bool closedByMe = false;

        void* (*oldShutdown)(void*, bool, std::int32_t, bool, void*) = nullptr;

        BNM::Class RunnerType() {
            static const BNM::Class type("Fusion", "NetworkRunner");
            return type;
        }

        BNM::Class DetailsType() {
            static const BNM::Class type("Fusion", "SessionInfo");
            return type;
        }

        void Tell(const std::string& text) { Runtime::Notify(kTitle, text); }

        bool Hosting(Il2CppObject* runner) {
            static BNM::Method<bool> method = RunnerType().GetMethod("get_IsSharedModeMasterClient", 0);
            return runner && method.IsValid() && method[runner]();
        }

        int HostNumber(Il2CppObject* runner) {
            static BNM::Method<std::int32_t> method = RunnerType().GetMethod("GetMasterClient", 0);
            return runner && method.IsValid() ? method[runner]() : 0;
        }

        Il2CppObject* Details(Il2CppObject* runner) {
            static BNM::Method<Il2CppObject*> method = RunnerType().GetMethod("get_SessionInfo", 0);
            return runner && method.IsValid() ? method[runner]() : nullptr;
        }

        bool IsOpen(Il2CppObject* runner) {
            static BNM::Method<bool> method = DetailsType().GetMethod("get_IsOpen", 0);
            Il2CppObject* details = Details(runner);
            return !details || !method.IsValid() || method[details]();
        }

        void SetOpen(Il2CppObject* runner, bool open) {
            static BNM::Method<void> method = DetailsType().GetMethod("set_IsOpen", 1);
            Il2CppObject* details = Details(runner);
            if (details && method.IsValid()) method[details](open);
        }

        void SendNow(Il2CppObject* runner) {
            static BNM::Field<Il2CppObject*> cloud = RunnerType().GetField("_cloudServices");
            static BNM::Field<Il2CppObject*> talker = BNM::Class("Fusion", "CloudServices").GetField("_communicator");
            static BNM::Method<Il2CppObject*> client = BNM::Class("Fusion", "CloudCommunicator").GetMethod("get_Client", 0);
            static BNM::Method<bool> send = BNM::Class("Photon.Realtime", "RealtimeClient").GetMethod("SendOutgoingCommands", 0);
            if (!cloud.IsValid() || !talker.IsValid() || !client.IsValid() || !send.IsValid()) return;
            Il2CppObject* services = cloud[runner]();
            Il2CppObject* line = services ? talker[services]() : nullptr;
            Il2CppObject* peer = line ? client[line]() : nullptr;
            if (peer) send[peer]();
        }

        std::string NameOf(int number) {
            if (number == 0) return "";
            for (NetPlayer* other : Mods::OtherPlayers()) if (NumberOf(other) == number) return other->DisplayName();
            return "";
        }

        Status Look() {
            Status next;
            next.code = Room::Code();
            Il2CppObject* runner = next.code.empty() ? nullptr : NetPlayer::Runner();
            if (!runner) return {};
            next.mine = Hosting(runner);
            next.open = IsOpen(runner);
            if (!next.mine) next.host = NameOf(HostNumber(runner));
            return next;
        }

        bool MayChange(const Status& room) {
            if (room.code.empty()) Tell("You are not in a room");
            else if (!room.mine) Tell("Only the host can do this. " + room.Who());
            return room.mine;
        }

        void SwitchLock() {
            const Status room = Look();
            if (change || !MayChange(room)) return;
            change = Change{!room.open, Runtime::Now() + kAnswerTime};
            if (!change->open) closedByMe = true;
            __android_log_print(ANDROID_LOG_INFO, kTag, "room: asking to %s it", change->open ? "unlock" : "lock");
            SetOpen(NetPlayer::Runner(), change->open);
        }

        void CheckLock(const Status& room, double time) {
            if (!room.code.empty() && room.open != change->open) {
                if (time < change->until) return;
                Tell(change->open ? "The game did not unlock the room, try again" : "The game did not lock the room, try again");
                SetOpen(NetPlayer::Runner(), !change->open);
                closedByMe = change->open;
            } else if (!room.code.empty()) {
                Tell(room.open ? "Unlocked, everyone can join again" : "Locked, nobody new can join");
                closedByMe = !room.open;
            }
            change.reset();
        }

        void CheckHeir(const Status& room, double time) {
            const std::string name = room.host.empty() ? heir->name : room.host;
            if (!room.code.empty() && room.mine) {
                if (time < heir->until) return;
                Tell("The game did not make " + heir->name + " the host, try again");
            } else if (!room.code.empty()) {
                Tell(name + (room.open ? " is the host now" : " is the host now, only they can unlock the room"));
            }
            heir.reset();
        }

        void* NewShutdown(void* runner, bool destroy, std::int32_t reason, bool force, void* method) {
            auto* own = static_cast<Il2CppObject*>(runner);
            if (std::exchange(closedByMe, false) && Hosting(own)) {
                SetOpen(own, true);
                SendNow(own);
            }
            return oldShutdown(runner, destroy, reason, force, method);
        }
    }

    std::string Status::Who() const {
        if (mine) return "You are the host";
        return host.empty() ? "Someone else is the host" : host + " is the host";
    }

    Status Now() {
        std::scoped_lock guard(lock);
        return now;
    }

    int NumberOf(NetPlayer* person) {
        static BNM::Method<std::int32_t> method = NetPlayer::Type().GetMethod("get_playerRef", 0);
        return method.IsValid() ? method[person]() : 0;
    }

    bool Asking(int number) {
        std::scoped_lock guard(lock);
        return asked && asked->number == number && Runtime::Now() < asked->until;
    }

    void Give(int number, const std::string& name) {
        static BNM::Method<void> method = RunnerType().GetMethod("SetMasterClient", 1);
        if (heir || !MayChange(Look())) return;
        if (!method.IsValid()) return Tell("Not in this game version");
        const double time = Runtime::Now();
        const bool sure = Asking(number);
        {
            std::scoped_lock guard(lock);
            asked.reset();
            if (!sure) asked = Heir{number, name, time + kAskTime};
        }
        if (!sure) return;
        __android_log_print(ANDROID_LOG_INFO, kTag, "room: passing the host on");
        heir = Heir{number, name, time + kAnswerTime};
        method[NetPlayer::Runner()](number);
    }

    void Tick() {
        const double time = Runtime::Now();
        if (!change && !heir && time < nextLook) return;
        nextLook = time + kLookTime;
        const Status next = Look();
        Status before = next;
        {
            std::scoped_lock guard(lock);
            std::swap(before, now);
        }
        if (change) CheckLock(next, time);
        if (heir) CheckHeir(next, time);
        if (next.mine && !before.host.empty() && before.code == next.code) Tell("You are the host of this room now");
    }

    void Register() {
        Mod& mod = Registry::AddButton(Category::kRoom, "Lock Room", "Nobody new can join until you unlock it, not even people who left. Only for the host", SwitchLock);
        mod.always = true;
        mod.supported = [] {
            return RunnerType().GetMethod("get_IsSharedModeMasterClient", 0).IsValid() && DetailsType().GetMethod("set_IsOpen", 1).IsValid() &&
                   DetailsType().GetMethod("get_IsOpen", 0).IsValid();
        };
    }

    void InstallHooks() {
        if (!RunnerType().IsValid()) return;
        const auto method = RunnerType().GetMethod("Shutdown", 3);
        if (method.IsValid()) BNM::BasicHook(method, NewShutdown, oldShutdown);
    }
}
