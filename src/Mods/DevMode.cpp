#include "DevMode.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

namespace BloodedVR::DevMode {
    using namespace Game;

    namespace {
        Mod* mod = nullptr;
        bool wasOn = false;
        bool previous = false;
        bool savedPrevious = false;
        double nextApply = 0.0;

        bool Supported() {
            return HasMethod("App", "get_state", 0)
                   && HasMethod("AppState", "get_user", 0)
                   && HasMethod("UserState", "get_isDeveloper", 0);
        }

        Il2CppObject* StateFlag() {
            static BNM::Method<Il2CppObject*> app = BNM::Class("AnimalCompany", "App").GetMethod("get_state", 0);
            static BNM::Method<Il2CppObject*> user = BNM::Class("AnimalCompany", "AppState").GetMethod("get_user", 0);
            static BNM::Method<Il2CppObject*> flag = BNM::Class("AnimalCompany", "UserState").GetMethod("get_isDeveloper", 0);
            if (!app.IsValid() || !user.IsValid() || !flag.IsValid()) return nullptr;
            Il2CppObject* appState = app();
            if (!appState) return nullptr;
            Il2CppObject* userState = user[appState]();
            if (!userState) return nullptr;
            return flag[userState]();
        }

        bool ReadFlag(Il2CppObject* primitive) {
            if (!primitive) return false;
            static BNM::Method<bool> getter = BNM::Class(primitive).GetMethod("get_value", 0);
            return getter.IsValid() ? getter[primitive]() : false;
        }

        void Write(Il2CppObject* primitive, bool value) {
            if (!primitive) return;
            static BNM::Method<void> setter = BNM::Class(primitive).GetMethod("set_value", 1);
            if (!setter.IsValid()) return;
            if (ReadFlag(primitive) == value) return;
            setter[primitive](value);
        }

        void PushWatch(bool isDev) {
            static BNM::Class sideMenu = Find("PlayerWatchSideMenuView");
            static BNM::Method<void> setter = sideMenu.IsValid() ? sideMenu.GetMethod("SetDeveloperMode", 1) : BNM::Method<void>();
            if (!sideMenu.IsValid() || !setter.IsValid()) return;
            for (UnityObject* object : Objects(sideMenu)) {
                if (object && object->Alive()) setter[object](isDev);
            }
        }

        void Apply() {
            const double now = Runtime::Now();
            if (now < nextApply) return;
            nextApply = now + 0.75;
            Il2CppObject* flag = StateFlag();
            if (flag && !savedPrevious) {
                previous = ReadFlag(flag);
                savedPrevious = true;
            }
            if (flag) Write(flag, true);
            PushWatch(true);
            wasOn = true;
        }

        void Restore() {
            if (!wasOn) return;
            Il2CppObject* flag = StateFlag();
            if (flag) Write(flag, previous);
            PushWatch(previous);
            wasOn = false;
            savedPrevious = false;
            nextApply = 0.0;
        }
    }

    bool Active() { return mod && mod->enabled.load() && Supported(); }

    void Register() {
        using namespace Registry;
        mod = &AddToggle(Category::kExperimental, "Dev Mode",
                         "Turns on the game's own developer mode, including the dev tab on your watch, and bypasses spawn, purchase and ownership limits",
                         Apply, Restore, Restore);
        mod->supported = Supported;
    }
}
