#include "Room.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Scene.hpp"

#include <android/log.h>

#include <cctype>
#include <mutex>

namespace BloodedVR::Room {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Room";
        constexpr const char* kTag = "Blooded.AC";
        constexpr std::size_t kLongestCode = 16;

        std::mutex lock;
        std::string now;
        std::string last;
        double nextLook = 0.0;
        double nextNameCheck = 0.0;
        bool namedPlayerPresent = false;

        void Enter(const std::string& code);

        bool IsNamedPlayer(const std::string& displayName) {
            std::string name;
            name.reserve(displayName.size());
            for (unsigned char ch : displayName) {
                if (!std::isspace(ch)) name.push_back(static_cast<char>(std::tolower(ch)));
            }
            return name.find("silly") != std::string::npos;
        }

        void CheckForNamedPlayer() {
            const double time = Runtime::Now();
            if (time < nextNameCheck) return;
            nextNameCheck = time + 0.25;

            if (Code().empty()) {
                namedPlayerPresent = false;
                return;
            }

            bool found = false;
            for (UnityObject* object : Objects(NetPlayer::Type())) {
                auto* other = reinterpret_cast<NetPlayer*>(object);
                if (other && other->Alive() && !other->IsMine() && IsNamedPlayer(other->DisplayName())) {
                    found = true;
                    break;
                }
            }

            if (found && !namedPlayerPresent) {
                namedPlayerPresent = true;
                Runtime::Notify(kTitle, "A matching player was detected. Joining a random public room.");
                Enter("");
            } else if (!found) {
                namedPlayerPresent = false;
            }
        }

        BNM::Class Program() { return Find("RoomJoinComputerProgram"); }

        std::string ReadCode() {
            static BNM::Method<Il2CppObject*> app = Find("App").GetMethod("get_state", 0);
            static BNM::Method<Il2CppObject*> session = Find("AppState").GetMethod("get_netSession", 0);
            static BNM::Method<Il2CppObject*> code = Find("NetSessionState").GetMethod("get_roomCode", 0);
            if (!app.IsValid() || !session.IsValid() || !code.IsValid()) return "";
            Il2CppObject* state = app();
            Il2CppObject* net = state ? session[state]() : nullptr;
            Il2CppObject* holder = net ? code[net]() : nullptr;
            if (!holder) return "";
            BNM::Method<BNM::Structures::Mono::String*> value = BNM::Class(holder).GetMethod("get_value", 0);
            BNM::Structures::Mono::String* text = value.IsValid() ? value[holder]() : nullptr;
            return text ? text->str() : "";
        }

        Il2CppObject* Computer() {
            const BNM::Class terminal = Find("ComputerTerminalMediator");
            if (terminal.IsValid() && terminal.GetField("_roomJoinProgram").IsValid()) {
                for (UnityObject* object : Objects(terminal)) {
                    BNM::Field<Il2CppObject*> field = terminal.GetField("_roomJoinProgram");
                    if (Il2CppObject* program = field[object]()) return program;
                }
            }
            static Pin own;
            if (!own.Get()) {
                const BNM::MethodBase constructor = Program().GetMethod(".ctor", 0);
                Il2CppObject* program = Program().CreateNewInstance();
                if (!program || !constructor.IsValid()) return nullptr;
                BNM::Method<void> build = constructor;
                build[program]();
                own.Set(program);
            }
            return static_cast<Il2CppObject*>(own.Get());
        }

        bool Supported() { return Program().IsValid() && Program().GetMethod("OnSubmitCommand", 1).IsValid() && Program().GetMethod("EnterRoom", 4).IsValid(); }

        void Enter(const std::string& code) {
            Il2CppObject* computer = Supported() ? Computer() : nullptr;
            if (!computer) {
                Runtime::Notify(kTitle, "Joining rooms is not possible in this game version");
                return;
            }
            __android_log_print(ANDROID_LOG_INFO, kTag, "room: joining %s", code.empty() ? "a random room" : "a code");
            if (code.empty()) {
                BNM::Method<Il2CppObject*> enter = Program().GetMethod("EnterRoom", 4);
                BNM::Structures::Mono::String* any = nullptr;
                enter[computer](any, true, true, false);
                return;
            }
            BNM::Method<void> submit = Program().GetMethod("OnSubmitCommand", 1);
            submit[computer](BNM::CreateMonoString(code));
        }

        void JoinRandom() {
            Runtime::Notify(kTitle, "Joining a random room");
            Enter("");
        }

        void JoinLast() {
            const std::string code = Last();
            if (code.empty()) Runtime::Notify(kTitle, "You have not been in another room yet");
            else Join(code);
        }
    }

    std::string Clean(const std::string& code) {
        std::string clean;
        for (const char letter : code) {
            if (letter >= 'a' && letter <= 'z') clean += static_cast<char>(letter - 'a' + 'A');
            else if ((letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '.' || letter == '>' || letter == '<' || letter == '-' || letter == '_' || letter == '\'') clean += letter;
        }
        return clean.substr(0, kLongestCode);
    }

    std::string Code() {
        std::scoped_lock guard(lock);
        return now;
    }

    std::string Last() {
        std::scoped_lock guard(lock);
        return last;
    }

    void Join(const std::string& code) {
        const std::string clean = Clean(code);
        if (clean.empty()) {
            Runtime::Notify(kTitle, "Type a valid room code");
        } else if (clean == Code()) {
            Runtime::Notify(kTitle, "You are already in " + clean);
        } else {
            Runtime::Notify(kTitle, "Joining " + clean);
            Enter(clean);
        }
    }

    void Tick() {
        CheckForNamedPlayer();
        const double time = Runtime::Now();
        if (time < nextLook) return;
        nextLook = time + 1.0;
        const std::string code = NetPlayer::Local() ? ReadCode() : "";
        std::scoped_lock guard(lock);
        if (code == now) return;
        if (!now.empty()) last = now;
        now = code;
    }

    void Register() {
        Registry::AddButton(Category::kRoom, "Join Menu Code", "Joins BLOODEDAC, the room for everyone who uses this menu", [] { Join(kMenuCode); }).supported = Supported;
        Registry::AddButton(Category::kRoom, "Join Random Room", "Leaves this room and joins a random public one", JoinRandom).supported = Supported;
        Registry::AddButton(Category::kRoom, "Go To Last Room", "Joins the room you were in before this one", JoinLast).supported = Supported;
        Registry::AddButton(Category::kRoom, "Leave Room", "Disconnects you from this room", Scene::Disconnect);
    }
}
