#include "AntiMute.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

namespace BloodedVR::AntiMute {
    using namespace Game;

    namespace {
        struct Flag {
            Mod* mod = nullptr;
            bool wasOn = false;
            bool previous = false;
            bool savedPrevious = false;
            double nextApply = 0.0;
        };

        Flag micMute;
        Flag sanctionMute;

        Il2CppObject* AppState() {
            static BNM::Method<Il2CppObject*> app = BNM::Class("AnimalCompany", "App").GetMethod("get_state", 0);
            return app.IsValid() ? app() : nullptr;
        }

        Il2CppObject* UserState() {
            static BNM::Method<Il2CppObject*> user = BNM::Class("AnimalCompany", "AppState").GetMethod("get_user", 0);
            Il2CppObject* appState = AppState();
            if (!appState || !user.IsValid()) return nullptr;
            return user[appState]();
        }

        Il2CppObject* InventoryState() {
            static BNM::Method<Il2CppObject*> inv = BNM::Class("AnimalCompany", "UserState").GetMethod("get_inventory", 0);
            Il2CppObject* userState = UserState();
            if (!userState || !inv.IsValid()) return nullptr;
            return inv[userState]();
        }

        Il2CppObject* SanctionsState() {
            static BNM::Method<Il2CppObject*> sanctions = BNM::Class("AnimalCompany", "UserState").GetMethod("get_sanctions", 0);
            Il2CppObject* userState = UserState();
            if (!userState || !sanctions.IsValid()) return nullptr;
            return sanctions[userState]();
        }

        Il2CppObject* MicMutedPrimitive() {
            static BNM::Method<Il2CppObject*> getter = BNM::Class("AnimalCompany", "UserInventoryState").GetMethod("get_isMicMuted", 0);
            Il2CppObject* inv = InventoryState();
            if (!inv || !getter.IsValid()) return nullptr;
            return getter[inv]();
        }

        Il2CppObject* SanctionMutePrimitive() {
            static BNM::Method<Il2CppObject*> getter = BNM::Class("AnimalCompany", "UserSanctionsState").GetMethod("get_isMuteActive", 0);
            Il2CppObject* sanctions = SanctionsState();
            if (!sanctions || !getter.IsValid()) return nullptr;
            return getter[sanctions]();
        }

        bool Read(Il2CppObject* primitive) {
            if (!primitive) return false;
            static BNM::Method<bool> getter = BNM::Class(primitive).GetMethod("get_value", 0);
            return getter.IsValid() ? getter[primitive]() : false;
        }

        void Write(Il2CppObject* primitive, bool value) {
            if (!primitive) return;
            static BNM::Method<void> setter = BNM::Class(primitive).GetMethod("set_value", 1);
            if (!setter.IsValid()) return;
            static BNM::Method<bool> getter = BNM::Class(primitive).GetMethod("get_value", 0);
            if (getter.IsValid() && getter[primitive]() == value) return;
            setter[primitive](value);
        }

        void Loop(Flag& flag, Il2CppObject* primitive, bool target) {
            const double now = Runtime::Now();
            if (now < flag.nextApply) return;
            flag.nextApply = now + 0.5;
            if (primitive && !flag.savedPrevious) {
                flag.previous = Read(primitive);
                flag.savedPrevious = true;
            }
            if (primitive) Write(primitive, target);
            flag.wasOn = true;
        }

        void Reset(Flag& flag, Il2CppObject* primitive) {
            if (!flag.wasOn) return;
            if (primitive) Write(primitive, flag.previous);
            flag.wasOn = false;
            flag.savedPrevious = false;
            flag.nextApply = 0.0;
        }

        bool HasOn(const char* ns, const char* name, const char* method) {
            BNM::Class owner(ns, name);
            return owner.IsValid() && owner.GetMethod(method, 0).IsValid();
        }

        bool MuteSupported() {
            return HasOn("AnimalCompany", "App", "get_state")
                   && HasOn("AnimalCompany", "AppState", "get_user")
                   && HasOn("AnimalCompany", "UserState", "get_inventory")
                   && HasOn("AnimalCompany", "UserInventoryState", "get_isMicMuted");
        }

        bool SanctionSupported() {
            return HasOn("AnimalCompany", "App", "get_state")
                   && HasOn("AnimalCompany", "AppState", "get_user")
                   && HasOn("AnimalCompany", "UserState", "get_sanctions")
                   && HasOn("AnimalCompany", "UserSanctionsState", "get_isMuteActive");
        }

        void ApplyMute() {
            Loop(micMute, MicMutedPrimitive(), false);
        }

        void RestoreMute() {
            Reset(micMute, MicMutedPrimitive());
        }

        void ApplyBan() {
            Loop(sanctionMute, SanctionMutePrimitive(), false);
        }

        void RestoreBan() {
            Reset(sanctionMute, SanctionMutePrimitive());
        }
    }

    void Register() {
        using namespace Registry;
        micMute.mod = &AddToggle(Category::kSelf, "Anti Mute",
                                 "Keeps your microphone unmuted. If something in the game mutes you, this flips it back",
                                 ApplyMute, RestoreMute, RestoreMute);
        micMute.mod->supported = MuteSupported;
        sanctionMute.mod = &AddToggle(Category::kSelf, "Anti Voice Chat Ban",
                                      "Keeps the server's voice chat mute sanction off, so a moderator mute does not silence you client-side",
                                      ApplyBan, RestoreBan, RestoreBan);
        sanctionMute.mod->supported = SanctionSupported;
    }
}
