#include "MobAccess.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Monsters.hpp"
#include "Online.hpp"

#include <atomic>
#include <cstdint>
#include <string>

namespace BloodedVR::MobAccess {
    using namespace Game;

    namespace {
        constexpr double kHoldSeconds = 5.0;
        constexpr double kArmWindow = 15.0;

        std::atomic<bool> unlocked{false};
        std::atomic<bool> arming{false};
        double armedAt = 0.0;
        double holdStart = 0.0;
        double holdTotal = 0.0;
        bool holding = false;

        bool OwnerUnlock() { return Online::Role() == Online::kOwner; }

        bool ChordHeld() {
            const auto& now = input.now;
            return now.leftGrip && now.rightGrip && now.leftTrigger && now.rightTrigger;
        }

        void Reset() {
            holding = false;
            holdStart = 0.0;
            holdTotal = 0.0;
        }

        void Finish() {
            unlocked.store(true);
            arming.store(false);
            Reset();
            Runtime::Notify("Mob Access", "Unlocked for this session");
        }
    }

    bool Unlocked() { return unlocked.load() || OwnerUnlock(); }

    bool Arming() { return arming.load(); }

    double ArmProgress() { return holdTotal / kHoldSeconds; }

    void ArmUnlock() {
        if (Unlocked()) {
            Runtime::Notify("Mob Access", "Already unlocked");
            return;
        }
        if (arming.load()) {
            Runtime::Notify("Mob Access", "Already arming, hold both grips and both triggers");
            return;
        }
        arming.store(true);
        armedAt = Runtime::Now();
        Reset();
        Runtime::Notify("Mob Access", "Hold both grips and both triggers for 5 seconds");
    }

    void CancelUnlock() {
        if (!arming.load()) return;
        arming.store(false);
        Reset();
        Runtime::Notify("Mob Access", "Unlock canceled");
    }

    void Relock() {
        if (!unlocked.load()) {
            Runtime::Notify("Mob Access", "Already locked");
            return;
        }
        unlocked.store(false);
        Monsters::Forget();
        Runtime::Notify("Mob Access", "Locked");
    }

    void Tick() {
        if (!arming.load()) return;
        const double now = Runtime::Now();
        if (now - armedAt > kArmWindow && holdTotal <= 0.0) {
            arming.store(false);
            Reset();
            Runtime::Notify("Mob Access", "Unlock timed out, press Start again");
            return;
        }
        const bool chord = ChordHeld();
        if (chord && !holding) {
            holding = true;
            holdStart = now;
        } else if (chord && holding) {
            holdTotal = now - holdStart;
            if (holdTotal >= kHoldSeconds) Finish();
        } else if (!chord && holding) {
            holding = false;
            holdStart = 0.0;
            holdTotal = 0.0;
            Runtime::Notify("Mob Access", "Hold broken, keep holding all four");
        }
    }

    void Register() {
        Mod& start = Registry::AddButton(Category::kMonsters, "Start Mob Access Unlock",
                                         "Press, then hold both grips and both triggers for 5 seconds to unlock Mob Access",
                                         ArmUnlock);
        Mod& cancel = Registry::AddButton(Category::kMonsters, "Cancel Mob Access Unlock",
                                          "Stops a Mob Access unlock in progress", CancelUnlock);
        Mod& relock = Registry::AddButton(Category::kMonsters, "Relock Mob Access",
                                          "Locks Mob Access again and clears your one monster", Relock);
        start.shown = [] { return !Unlocked(); };
        cancel.shown = [] { return Arming(); };
        relock.shown = [] { return Unlocked(); };
    }
}
