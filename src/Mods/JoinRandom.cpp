#include "JoinRandom.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include "Room.hpp"
#include "Tutorial.hpp"

#include <optional>
#include <string>

namespace BloodedVR::JoinRandom {
    namespace {
        constexpr const char* kTitle = "Join Menu User";
        constexpr double kArriveTime = 40.0;

        double nextCheck = 0.0;
        double giveUp = 0.0;
        std::string from;
        std::string going;

        void Go(const Online::OpenRoom& room) {
            const std::string code = Room::Clean(room.code);
            const std::string here = Room::Code();
            if (code.empty()) {
                Runtime::Notify(kTitle, "That room is not open any more, try again");
            } else if (code == here) {
                Runtime::Notify(kTitle, "You are already in the same room");
            } else if (room.mode < 0 || !Room::JoinExisting(code, room.mode)) {
                Room::Join(code);
            } else {
                from = here;
                going = code;
                giveUp = Runtime::Now() + kArriveTime;
                Runtime::Notify(kTitle, "Joining a room in " + Room::ModeName(room.mode) + " with " + std::to_string(room.players) + (room.players == 1 ? " player" : " players"));
            }
        }

        void Press() {
            const Room::Place here = Room::Here();
            if (!Online::Connected() || here.version.empty()) {
                Runtime::Notify(kTitle, "Not online yet, try again in a moment");
                return;
            }
            Online::JoinRandom(here.version, here.region, [](bool worked, const std::string& problem, const Online::OpenRoom& room) {
                if (worked) Go(room);
                else Runtime::Notify(kTitle, problem);
            });
        }

        void Arrive(const std::string& code, double now) {
            if (going.empty() || code.empty() || code == from) {
                if (now > giveUp) going.clear();
                return;
            }
            if (Room::Clean(code) != going) Runtime::Notify(kTitle, "That room just closed, so you are in a public one. Try again");
            going.clear();
        }
    }

    void Register() {
        Registry::AddButton(Category::kOnline, "Join Random Menu User",
                "Joins an open room of someone who uses this menu and has Joinable on",
                Press).always = true;
    }

    void Tick() {
        const double now = Runtime::Now();
        if (now < nextCheck) return;
        nextCheck = now + 1.0;
        const Room::Place here = Room::Here();
        Arrive(here.code, now);
        std::optional<Online::OpenRoom> room;
        if (Options::joinable.On() && here.open && !Tutorial::Running()) room = Online::OpenRoom{here.code, here.mode, here.version, here.region, here.players, here.most};
        Online::SetJoinable(room);
    }
}
