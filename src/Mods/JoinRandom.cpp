#include "JoinRandom.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include "Room.hpp"

#include <string>

namespace BloodedVR::JoinRandom {
    namespace {
        Mod* joinable = nullptr;
        double nextCheck = 0.0;
        bool synced = false;
        bool lastOn = false;
        std::string lastRoom;

        void Press() {
            if (!Online::Connected()) {
                Runtime::Notify("Join Random Menu User", "Not online yet. Try again in a moment");
                return;
            }
            Online::JoinRandom([](bool worked, const std::string& nameOrProblem, const std::string& code) {
                if (!worked || code.empty()) {
                    Runtime::Notify("Join Random Menu User", nameOrProblem.empty() ? "No joinable menu users are online" : nameOrProblem);
                    return;
                }
                Runtime::Notify("Join Random Menu User", "Joining " + nameOrProblem + "'s room");
                Room::Join(code);
            });
        }
    }

    void Register() {
        joinable = &Registry::AddToggle(Category::kOnline, "Joinable",
                "Let other menu users join your current room. This is off until you enable it",
                [] {}, [] { synced = false; },
                [] { Online::SetJoinable(false, ""); synced = false; });
        Registry::AddButton(Category::kOnline, "Join Random Menu User",
                "Joins a random room belonging to someone who has enabled Joinable", Press);
    }

    void Tick() {
        const double now = Runtime::Now();
        if (now < nextCheck) return;
        nextCheck = now + 1.0;
        if (!Online::Connected()) { synced = false; return; }
        const bool on = joinable && joinable->enabled.load();
        const std::string room = Room::Code();
        if (synced && on == lastOn && room == lastRoom) return;
        lastOn = on;
        lastRoom = room;
        synced = true;
        Online::SetJoinable(on && !room.empty(), room);
    }
}
