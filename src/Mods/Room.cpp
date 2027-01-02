#include "Room.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Scene.hpp"

#include <android/log.h>

#include <cstdint>
#include <cstdio>
#include <iterator>
#include <mutex>

namespace BloodedVR::Room {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Room";
        constexpr const char* kTag = "BLOODED.AC";
        constexpr std::size_t kLongestCode = 16;

        constexpr int kSandbox = 3;
        constexpr const char* kModes[] = {"Adventure", "Arena", "Hardcore", "Sandbox", "Classic"};

        std::mutex lock;
        Place now;
        Place last;
        double nextLook = 0.0;

        BNM::Class Program() { return Find("RoomJoinComputerProgram"); }

        Il2CppObject* State(Il2CppObject* owner, const char* name) {
            if (!owner) return nullptr;
            BNM::Method<Il2CppObject*> method = BNM::Class(owner).GetMethod(name, 0);
            return method.IsValid() ? method[owner]() : nullptr;
        }

        template <class T>
        T Value(Il2CppObject* owner, const char* name, T other) {
            Il2CppObject* holder = State(owner, name);
            if (!holder) return other;
            BNM::Field<T> value = BNM::Class(holder).GetField("_value");
            return value.IsValid() ? value[holder]() : other;
        }

        std::string TextOf(Il2CppObject* owner, const char* name) {
            auto* text = Value<BNM::Structures::Mono::String*>(owner, name, nullptr);
            return text ? text->str() : "";
        }

        Il2CppObject* AppState() {
            static BNM::Method<Il2CppObject*> state = Find("App").GetMethod("get_state", 0);
            return state.IsValid() ? state() : nullptr;
        }

        Place Read() {
            static const BNM::Class info = BNM::Class("Fusion", "SessionInfo");
            static BNM::Method<Il2CppObject*> session = BNM::Class("Fusion", "NetworkRunner").GetMethod("get_SessionInfo", 0);
            static BNM::Method<BNM::Structures::Mono::String*> region = info.GetMethod("get_Region", 0);
            static BNM::Method<int> players = info.GetMethod("get_PlayerCount", 0);
            static BNM::Method<int> most = info.GetMethod("get_MaxPlayers", 0);
            static BNM::Method<bool> open = info.GetMethod("get_IsOpen", 0);
            Il2CppObject* state = AppState();
            Il2CppObject* net = State(state, "get_netSession");
            Place place;
            place.version = Hash(TextOf(state, "get_photonVersion"));
            if (NetPlayer::Local()) place.code = TextOf(net, "get_roomCode");
            if (place.code.empty()) return place;
            place.mode = Value<int>(net, "get_gameMode", -1);
            Il2CppObject* runner = NetPlayer::Runner();
            Il2CppObject* details = runner && session.IsValid() ? session[runner]() : nullptr;
            if (!details || !region.IsValid() || !players.IsValid() || !most.IsValid() || !open.IsValid()) return place;
            BNM::Structures::Mono::String* where = region[details]();
            place.region = where ? where->str() : "";
            place.players = players[details]();
            place.most = most[details]();
            const bool usual = place.mode >= 0 && place.mode < static_cast<int>(std::size(kModes)) && place.mode != kSandbox;
            place.open = usual && open[details]() && Value<bool>(net, "get_isConnected", false) && !Value<bool>(net, "get_isBOSSRoom", false);
            return place;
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

        bool Target(const std::string& code, int mode, bool existing) {
            const BNM::Class properties = Find("SessionProperties");
            const BNM::Class action = Find("SetTargetRoomAction");
            const BNM::Class base = Find("BaseAction");
            BNM::Method<void> schedule = Find("App").GetMethod("ScheduleAction", 1);
            BNM::Method<void> plain = properties.GetMethod(".ctor", 0);
            BNM::Method<void> build = action.GetMethod(".ctor", 5);
            BNM::Field<bool> open = properties.GetField("isPublic");
            if (!schedule.IsValid() || !plain.IsValid() || !build.IsValid() || !open.IsValid() || !base.IsValid()) return false;
            Il2CppObject* room = properties.CreateNewInstance();
            Il2CppObject* target = action.CreateNewInstance();
            auto* list = base.NewArray<Il2CppObject*>(1);
            if (!room || !target || !list) return false;
            plain[room]();
            if (!existing) open[room] = false;
            build[target](BNM::CreateMonoString(code), mode, room, 0, existing);
            list->m_Items[0] = target;
            __android_log_print(ANDROID_LOG_INFO, kTag, "room: joining a code in mode %d, existing %d", mode, existing);
            schedule(list);
            return true;
        }

        void JoinLast() {
            Place to;
            int mode = -1;
            {
                std::scoped_lock guard(lock);
                to = last;
                mode = now.mode;
            }
            const std::string code = Clean(to.code);
            if (code.empty()) {
                Runtime::Notify(kTitle, "You have not been in another room yet");
            } else if (to.mode < 0 || to.mode == mode || !Target(code, to.mode, false)) {
                Join(code);
            } else {
                Runtime::Notify(kTitle, "Joining " + code + " in " + ModeName(to.mode));
            }
        }
    }

    std::string Clean(const std::string& code) {
        std::string clean;
        for (const char letter : code) {
            if (letter >= 'a' && letter <= 'z') clean += static_cast<char>(letter - 'a' + 'A');
            else if ((letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9')) clean += letter;
        }
        return clean.substr(0, kLongestCode);
    }

    std::string Hash(const std::string& text) {
        if (text.empty()) return "";
        std::uint64_t hash = 0xcbf29ce484222325ULL;
        for (const char letter : text) hash = (hash ^ static_cast<unsigned char>(letter)) * 0x100000001b3ULL;
        char key[13];
        std::snprintf(key, sizeof key, "%012llX", static_cast<unsigned long long>(hash & 0xFFFFFFFFFFFFULL));
        return key;
    }

    Place Here() {
        std::scoped_lock guard(lock);
        return now;
    }

    std::string Code() { return Here().code; }

    std::string Last() {
        std::scoped_lock guard(lock);
        return last.code;
    }

    std::string ModeName(int mode) { return mode >= 0 && mode < static_cast<int>(std::size(kModes)) ? kModes[mode] : ""; }

    bool JoinExisting(const std::string& code, int mode) {
        const std::string clean = Clean(code);
        return !clean.empty() && Target(clean, mode, true);
    }

    void Join(const std::string& code) {
        const std::string clean = Clean(code);
        if (clean.empty()) {
            Runtime::Notify(kTitle, "Type a code with letters or numbers");
        } else if (clean == Code()) {
            Runtime::Notify(kTitle, "You are already in " + clean);
        } else {
            Runtime::Notify(kTitle, "Joining " + clean);
            Enter(clean);
        }
    }

    bool Supported() { return Program().IsValid() && Program().GetMethod("OnSubmitCommand", 1).IsValid() && Program().GetMethod("EnterRoom", 4).IsValid(); }

    void JoinOwn(const std::string& code) { Enter(Clean(code)); }

    void JoinPublic() {
        Runtime::Notify(kTitle, "Joining a random room");
        Enter("");
    }

    void Tick() {
        const double time = Runtime::Now();
        if (time < nextLook) return;
        nextLook = time + 1.0;
        Place here = Read();
        std::scoped_lock guard(lock);
        const bool moved = here.code != now.code || (!here.code.empty() && here.mode != now.mode);
        if (moved && !now.code.empty()) last = now;
        now = std::move(here);
    }

    void Register() {
        const auto travel = [](Mod& mod) {
            mod.supported = Supported;
            mod.always = true;
        };
        travel(Registry::AddButton(Category::kRoom, "Join Menu Code", "Joins BLOODED.AC, the room for everyone who uses this menu", [] { Join(kMenuCode); }));
        travel(Registry::AddButton(Category::kRoom, "Join Random Room", "Leaves this room and joins a random public one", JoinPublic));
        travel(Registry::AddButton(Category::kRoom, "Go To Last Room", "Joins the room you were in before this one", JoinLast));
        Registry::AddButton(Category::kRoom, "Leave Room", "Disconnects you from this room", Scene::Disconnect).always = true;
    }
}
