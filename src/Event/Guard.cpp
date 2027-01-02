#include "Guard.hpp"

#include "Core.hpp"
#include "Game.hpp"
#include "MenuUsers.hpp"
#include "Online.hpp"
#include "Pace.hpp"
#include "Sound.hpp"

#include <string>

namespace BloodedVR::Guard {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Event";
        constexpr double kPutAway = 10.0;
        constexpr float kHold = 1.5f;

        Pace room;
        Pace hold;
        double dropAt = 0.0;
        bool dropped = false;

        bool CanLock() {
            static const bool can = HasMethod("HandInteractor", "LockLocalGrab", 1);
            return can;
        }

        bool DropAll() {
            static BNM::Method<void> drop = BNM::Class("AnimalCompany.Monsters", "HeldItemDrop").GetMethod("DropAllLocal", 2);
            NetPlayer* me = NetPlayer::Local();
            if (!drop.IsValid() || !me || !me->Alive()) return false;
            drop(me, kHold);
            return true;
        }

        void Begin() {
            SoundBoard::Stop();
            Runtime::SetPaused(true);
            dropAt = Runtime::Now() + kPutAway;
            dropped = false;
            Runtime::Notify(kTitle, "Mods are paused until the owner's event is over");
            if (CanLock()) Runtime::Notify(kTitle, "Put your items away, grabbing locks in " + std::to_string(static_cast<int>(kPutAway)) + " seconds");
        }

        void End() {
            Runtime::SetPaused(false);
            if (!Runtime::Locked()) Runtime::Notify(kTitle, "It is over, your mods are back");
        }

        void Hold() {
            static BNM::Method<void> lock = Find("HandInteractor").GetMethod("LockLocalGrab", 1);
            if (!CanLock() || Runtime::Now() < dropAt || !hold.Due(0.5)) return;
            if (!dropped) dropped = DropAll();
            lock(kHold);
        }
    }

    void Tick() {
        if (room.Due(1.0)) Online::StandIn(MenuUsers::RoomKey());
        const bool wanted = Online::Protected() && !Runtime::Locked();
        if (wanted != Runtime::Paused()) wanted ? Begin() : End();
        if (wanted) Hold();
    }
}
