#include "OwnerControl.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "MenuUsers.hpp"
#include "Online.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace BloodedVR::OwnerControl {
    namespace {
        std::vector<std::string> modNames;
        Setting* target = nullptr;
        Setting* pick = nullptr;

        bool IsOwner() { return Online::Role() == Online::kOwner; }

        std::pair<std::uint32_t, std::string> Resolve() {
            const auto people = MenuUsers::InRoom();
            if (!target || people.empty()) return {};
            const int index = std::clamp(target->Int(), 0, static_cast<int>(people.size()) - 1);
            return people[index];
        }

        std::string PickedMod() {
            if (!pick || modNames.empty()) return "";
            return modNames[std::clamp(pick->Int(), 0, static_cast<int>(modNames.size()) - 1)];
        }

        void Send(bool enabled) {
            const auto [net, name] = Resolve();
            if (!net) { Runtime::Notify("Owner", "No menu user is selected"); return; }
            const std::string mod = PickedMod();
            if (mod.empty() || mod == "(none)") { Runtime::Notify("Owner", "No mod is selected"); return; }
            const std::string payload = "set:" + mod + ":" + (enabled ? "on" : "off");
            Online::OwnerPoke(net, MenuUsers::RoomKey(), payload, [name, mod, enabled](bool worked, const std::string& problem) {
                if (worked) Runtime::Notify("Owner", (enabled ? "Enabled " : "Disabled ") + mod + " on " + name);
                else Runtime::Notify("Owner", problem);
            });
        }

        void ShowTarget() {
            const auto [net, name] = Resolve();
            if (!net) Runtime::Notify("Owner", "No menu user is selected");
            else Runtime::Notify("Owner", "Target is " + name);
        }

        void Grant(int role, const char* readable) {
            const auto [net, name] = Resolve();
            if (!net) { Runtime::Notify("Owner", "No menu user is selected"); return; }
            Online::OwnerGrant(net, MenuUsers::RoomKey(), role, [name, readable](bool worked, const std::string& problem) {
                if (worked) Runtime::Notify("Owner", std::string(readable) + " set on " + name);
                else Runtime::Notify("Owner", problem);
            });
        }

        void GrantPlayer() { Grant(0, "Player"); }
        void GrantTester() { Grant(1, "Beta Tester"); }
        void GrantHost() { Grant(2, "Event Host"); }
        void GrantAdmin() { Grant(3, "Admin"); }
        void GrantVIP() { Grant(5, "VIP"); }
        void GrantCoolPerson() { Grant(6, "Cool Person"); }

        void Apply(const std::string& by, const std::string& payload) {
            if (payload.compare(0, 4, "set:") != 0) return;
            const std::size_t colon = payload.rfind(':');
            if (colon == std::string::npos || colon <= 4) return;
            const std::string modName = payload.substr(4, colon - 4);
            const std::string state = payload.substr(colon + 1);
            if (state != "on" && state != "off") return;
            for (const auto& entry : Registry::Mods()) {
                Mod& mod = *entry;
                if (mod.name != modName || mod.type != ModType::Togglable || !mod.available.load()) continue;
                Runtime::SetEnabled(mod, state == "on", false);
                Runtime::Notify("Owner", by + (state == "on" ? " turned on " : " turned off ") + modName);
                return;
            }
        }

        void BuildModList() {
            modNames.clear();
            for (const auto& mod : Registry::Mods()) if (mod->type == ModType::Togglable) modNames.push_back(mod->name);
            std::sort(modNames.begin(), modNames.end());
            if (modNames.empty()) modNames.push_back("(none)");
        }
    }

    void Register() {
        Online::SetHeard(Apply);
        BuildModList();
        target = &Registry::AddSetting(std::make_unique<Setting>("owner_target", "Owner Target Menu User Slot", "Online", SettingKind::Integer, 0.0f, 0.0f, 63.0f, 1.0f));
        pick = &Registry::AddSetting(std::make_unique<Setting>("owner_mod", "Owner Mod", "Online", SettingKind::Choice, 0.0f, 0.0f, static_cast<float>(modNames.size() - 1), 1.0f, modNames));

        Registry::AddButton(Category::kOnline, "Owner Pick Target", "Shows the menu user in the selected target slot", ShowTarget).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Turn Mod On", "Enables the selected mod for the selected menu user", [] { Send(true); }).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Turn Mod Off", "Disables the selected mod for the selected menu user", [] { Send(false); }).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Grant Beta Tester", "Gives the selected menu user the Beta Tester role", GrantTester).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Grant Event Host", "Gives the selected menu user the Event Host role", GrantHost).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Grant Admin", "Gives the selected menu user the Admin role", GrantAdmin).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Grant VIP", "Gives the selected menu user the VIP role", GrantVIP).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Grant Cool Person", "Gives the selected menu user the Cool Person role", GrantCoolPerson).shown = IsOwner;
        Registry::AddButton(Category::kOnline, "Owner Remove Role", "Returns the selected menu user to the Player role", GrantPlayer).shown = IsOwner;
    }
}
