#include "CosmeticUnlock.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Hook.hpp"

#include <atomic>

namespace BloodedVR::CosmeticUnlock {
    using namespace Game;

    namespace {
        Mod* mod = nullptr;
        bool wasOn = false;
        bool previous = false;
        bool savedPrevious = false;
        double nextApply = 0.0;
        std::atomic<bool> hookArmed{false};
        std::atomic<bool> hookActive{false};

        bool (*originalIsOwned)(void*, void*) = nullptr;

        bool IsOwnedHook(void* self, void* itemId) {
            if (hookActive.load()) return true;
            return originalIsOwned ? originalIsOwned(self, itemId) : false;
        }

        bool Supported() {
            return HasMethod("App", "get_state", 0)
                   && HasMethod("AppState", "get_user", 0)
                   && HasMethod("UserState", "get_inventory", 0)
                   && HasMethod("UserInventoryState", "get_devOwnAllAvatarItemsOverride", 0)
                   && HasMethod("UserInventoryState", "IsAvatarItemOwned", 1);
        }

        Il2CppObject* InventoryState() {
            static BNM::Method<Il2CppObject*> app = BNM::Class("AnimalCompany", "App").GetMethod("get_state", 0);
            static BNM::Method<Il2CppObject*> user = BNM::Class("AnimalCompany", "AppState").GetMethod("get_user", 0);
            static BNM::Method<Il2CppObject*> inv = BNM::Class("AnimalCompany", "UserState").GetMethod("get_inventory", 0);
            if (!app.IsValid() || !user.IsValid() || !inv.IsValid()) return nullptr;
            Il2CppObject* appState = app();
            if (!appState) return nullptr;
            Il2CppObject* userState = user[appState]();
            if (!userState) return nullptr;
            return inv[userState]();
        }

        Il2CppObject* Flag(Il2CppObject* inventory) {
            if (!inventory) return nullptr;
            static BNM::Method<Il2CppObject*> getter = BNM::Class("AnimalCompany", "UserInventoryState")
                                                      .GetMethod("get_devOwnAllAvatarItemsOverride", 0);
            return getter.IsValid() ? getter[inventory]() : nullptr;
        }

        void WriteFlag(Il2CppObject* primitive, bool value) {
            if (!primitive) return;
            static BNM::Method<void> setter = BNM::Class(primitive).GetMethod("set_value", 1);
            static BNM::Method<bool> getter = BNM::Class(primitive).GetMethod("get_value", 0);
            if (!setter.IsValid()) return;
            const bool now = getter.IsValid() ? getter[primitive]() : false;
            if (now == value) return;
            setter[primitive](value);
        }

        void InstallHook() {
            if (hookArmed.load()) return;
            Game::Hook("UserInventoryState", "IsAvatarItemOwned", 1, &IsOwnedHook, originalIsOwned);
            hookArmed.store(true);
        }

        void Apply() {
            InstallHook();
            hookActive.store(true);
            const double now = Runtime::Now();
            if (now < nextApply) return;
            nextApply = now + 0.75;
            Il2CppObject* inventory = InventoryState();
            Il2CppObject* flag = Flag(inventory);
            if (!flag) return;
            if (!savedPrevious) {
                static BNM::Method<bool> getter = BNM::Class(flag).GetMethod("get_value", 0);
                previous = getter.IsValid() ? getter[flag]() : false;
                savedPrevious = true;
            }
            WriteFlag(flag, true);
            wasOn = true;
        }

        void Restore() {
            hookActive.store(false);
            if (!wasOn) return;
            Il2CppObject* flag = Flag(InventoryState());
            if (flag) WriteFlag(flag, previous);
            wasOn = false;
            savedPrevious = false;
            nextApply = 0.0;
        }
    }

    bool Active() { return mod && mod->enabled.load() && Supported(); }

    void Register() {
        using namespace Registry;
        mod = &AddToggle(Category::kVisual, "Unlock All Cosmetics",
                         "Treats every avatar item as owned, so you can wear anything from your loadout. The game server may still reject items it does not see on your account",
                         Apply, Restore, Restore);
        mod->supported = Supported;
    }
}
