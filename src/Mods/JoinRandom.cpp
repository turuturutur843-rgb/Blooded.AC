#include "JoinRandom.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include "Room.hpp"

#include <memory>
#include <string>

namespace BloodedVR::JoinRandom {
    namespace {
        Setting* joinableSetting = nullptr;
        double nextCheck = 0.0;
        bool lastOn = false;
        std::string lastCode;
        bool synced = false;

        void Press() {
            if (!Online::Connected()) {
                Runtime::Notify("Join Random Menu User", "Not online yet. Try again in a moment");
                return;
            }

            Online::JoinRandom([](bool worked, const std::string& nameOrProblem, const std::string& code) {
                if (!worked || code.empty()) {
                    Runtime::Notify("Join Random Menu User", nameOrProblem.empty() ? "No one has made their room joinable" : nameOrProblem);
                    return;
                }
                Runtime::Notify("Join Random Menu User", "Joining " + nameOrProblem + "'s room");
                Room::Join(code);
            });
        }
    }

    void Register() {
        joinableSetting = &Registry::AddSetting(std::make_unique<Setting>(
                "joinable", "Let Others Join Me", "Online", SettingKind::Toggle,
                0.0f, 0.0f, 1.0f, 1.0f));
        Registry::AddButton(Category::kOnline, "Join Random Menu User",
                            "Joins a random menu user's room when they have enabled Let Others Join Me", Press);
    }

    void Tick() {
        const double now = Runtime::Now();
        if (now < nextCheck) return;
        nextCheck = now + 1.0;

        if (!Online::Connected()) {
            synced = false;
            return;
        }

        const bool on = joinableSetting && joinableSetting->On();
        const std::string code = on ? Room::Code() : "";
        if (synced && on == lastOn && code == lastCode) return;

        lastOn = on;
        lastCode = code;
        synced = true;
        Online::SetJoinable(on, code);
    }
}
