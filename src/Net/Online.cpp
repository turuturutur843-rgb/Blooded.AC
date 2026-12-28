#include "Online.hpp"
#include "Core.hpp"
#include "Link.hpp"
#include "Room.hpp"

#include <json.hpp>

#include <android/log.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <random>
#include <stdexcept>
#include <thread>

namespace BloodedVR::Online {
    using nlohmann::json;

    namespace {
        #ifndef BLOODED_SERVER_HOST
        #define BLOODED_SERVER_HOST "blooded-ac.taile72e9a.ts.net"
        #endif
        #ifndef BLOODED_SERVER_PORT
        #define BLOODED_SERVER_PORT 443
        #endif
        #ifndef BLOODED_SERVER_SECURE
        #define BLOODED_SERVER_SECURE 1
        #endif
        constexpr Net::Address kServer{BLOODED_SERVER_HOST, BLOODED_SERVER_PORT, BLOODED_SERVER_SECURE != 0};
        constexpr const char* kVersion = "1.0.0";
        constexpr double kFirstWait = 5.0;
        constexpr double kLongestWait = 300.0;
        constexpr double kRefusedWait = 900.0;
        constexpr double kPingGap = 25.0;
        constexpr double kSilence = 70.0;
        constexpr std::size_t kOwnerKey = 156;

        using Answer = std::function<void(const json&)>;

        struct Refused : std::runtime_error {
            using std::runtime_error::runtime_error;
        };

        struct Place {
            std::string room;
            std::uint32_t id = 0;

            bool operator==(const Place&) const = default;
        };

        std::mutex lock;
        std::condition_variable changed;
        std::string status = "Off";
        bool connected = false;
        int count = 0;
        int role = 0;
        int newest = 0;
        bool banned = false;
        bool permanentBan = false;
        std::string banReason;
        std::string banUntil;
        int banRemaining = 0;
        double banUpdatedAt = 0.0;
        std::string displayName;
        std::string announcedDisplayName;
        Place wanted;
        std::map<std::uint32_t, int> members;
        std::map<std::uint32_t, BlackHoleState> blackholes;
        double nextBlackHoleSend = 0.0;
        std::deque<std::string> outbox;
        std::map<int, Answer> waiting;
        int nextQuestion = 0;

        std::string Text(const json& from, const char* key) {
            return from.is_object() && from.contains(key) && from[key].is_string() ? from[key].get<std::string>() : "";
        }

        std::int64_t Number(const json& from, const char* key) {
            return from.is_object() && from.contains(key) && from[key].is_number_integer() ? from[key].get<std::int64_t>() : 0;
        }

        json Part(const json& from, const char* key) { return from.is_object() && from.contains(key) ? from[key] : json(); }

        bool Worked(const json& answer) { return answer.is_object() && answer.contains("ok") && answer["ok"] == true; }

        std::string Problem(const json& answer) {
            const std::string text = Text(answer, "error");
            return text.empty() ? "The server had a problem" : text;
        }

        std::filesystem::path AccountFile() { return Config::Folder() / "account.json"; }
        std::filesystem::path OwnerFile() { return Config::Folder() / "owner.txt"; }

        void SetStatus(const std::string& text) {
            std::scoped_lock guard(lock);
            status = text;
        }

        json Call(const std::string& path, const json& body) {
            const json answer = json::parse(Net::Post(kServer, path, body.dump()), nullptr, false);
            if (answer.is_discarded() || Text(answer, "error") == "not found") throw std::runtime_error("The server is not ready");
            return answer;
        }

        json LoadAccount() {
            std::ifstream stream(AccountFile());
            const json account = stream ? json::parse(stream, nullptr, false) : json();
            return Text(account, "id").empty() || Text(account, "key").empty() ? json() : account;
        }

        json Register() {
            const json answer = Call("/ac/api/register", json::object());
            if (!Worked(answer)) throw Refused(Problem(answer));
            const json account = {{"id", Text(Part(answer, "data"), "id")}, {"key", Text(Part(answer, "data"), "key")}};
            std::error_code ignored;
            std::filesystem::create_directories(Config::Folder(), ignored);
            std::ofstream(AccountFile(), std::ios::trunc) << account.dump(2);
            return account;
        }

        std::string Ticket() {
            json account = LoadAccount();
            const bool known = !account.is_null();
            if (!known) account = Register();
            json answer = Call("/ac/api/session", account);
            if (known && Text(answer, "error") == "bad account") answer = Call("/ac/api/session", Register());
            if (!Worked(answer)) throw Refused(Problem(answer));
            return Text(Part(answer, "data"), "ticket");
        }

        std::string OwnerKey() {
            std::ifstream stream(OwnerFile());
            std::string key;
            stream >> key;
            const bool digits = std::all_of(key.begin(), key.end(), [](char letter) { return letter >= '0' && letter <= '9'; });
            return key.size() == kOwnerKey && digits ? key : "";
        }

        void Welcome(const json& message, bool claimed) {
            static bool greeted = false;
            const int online = static_cast<int>(Number(message, "online"));
            const int mine = static_cast<int>(Number(Part(message, "me"), "role"));
            {
                std::scoped_lock guard(lock);
                connected = true;
                status = "Online";
                count = online;
                role = mine;
            }
            if (claimed && mine == kOwner) {
                std::error_code ignored;
                std::filesystem::remove(OwnerFile(), ignored);
                Runtime::Notify("Owner", "You are now the owner of Blooded.AC");
            } else if (claimed) {
                Runtime::Notify("Owner", "The server did not accept the key in owner.txt");
            }
            __android_log_print(ANDROID_LOG_INFO, "Blooded.AC", "online: connected, role %d, %d online", mine, online);
            if (greeted) return;
            greeted = true;
            Runtime::Notify("Online", std::to_string(online) + (online == 1 ? " menu user online" : " menu users online") + (mine == kOwner ? ", you are the owner" : ""));
        }

        void ShowRoom(const json& message) {
            std::map<std::uint32_t, int> next;
            for (const json& user : Part(message, "users")) {
                const auto id = static_cast<std::uint32_t>(Number(user, "id"));
                next[id] = std::max(next[id], static_cast<int>(Number(user, "role")));
            }
            std::scoped_lock guard(lock);
            if (Text(message, "room") == wanted.room) members = std::move(next);
        }

        void Finish(const json& message) {
            Answer answer;
            {
                std::scoped_lock guard(lock);
                const auto found = waiting.find(static_cast<int>(Number(message, "seq")));
                if (found == waiting.end()) return;
                answer = std::move(found->second);
                waiting.erase(found);
            }
            Runtime::Post([answer = std::move(answer), message] { answer(message); });
        }

        void ShowNewest(int build) {
            {
                std::scoped_lock guard(lock);
                if (build <= newest) return;
                newest = build;
            }
            if (Outdated()) Runtime::Notify("Update Available", "Build " + std::to_string(build) + " is out, you have " + std::to_string(Build()) + ". Open the Blooded.AC Launcher and press Update");
        }

        void Handle(const std::string& text, bool claimed) {
            const json message = json::parse(text, nullptr, false);
            const std::string kind = Text(message, "t");
            if (kind == "welcome") Welcome(message, claimed);
            else if (kind == "room") ShowRoom(message);
            else if (kind == "blackhole") {
                const std::string room = Text(message, "room");
                const auto id = static_cast<std::uint32_t>(Number(message, "id"));
                std::scoped_lock guard(lock);
                if (room != wanted.room || id == 0) return;
                if (!message.value("active", false)) {
                    blackholes.erase(id);
                } else {
                    BlackHoleState hole;
                    hole.x = message.value("x", 0.0f);
                    hole.y = message.value("y", 0.0f);
                    hole.z = message.value("z", 0.0f);
                    hole.size = message.value("size", 0.0f);
                    hole.phase = static_cast<int>(Number(message, "phase"));
                    blackholes[id] = hole;
                }
            }
            else if (kind == "join_room") {
                const std::string room = Text(message, "room");
                if (!room.empty()) Runtime::Post([room] { Room::Join(room); });
            }
            else if (kind == "result") Finish(message);
            else if (kind == "build") ShowNewest(static_cast<int>(Number(message, "n")));
            else if (kind == "banned" || kind == "ban_status") {
                std::scoped_lock guard(lock);
                banned = message.value("banned", kind == "banned");
                banReason = banned ? Text(message, "reason") : "";
                banUntil = banned ? Text(message, "until") : "";
                banRemaining = banned ? static_cast<int>(std::max<std::int64_t>(0, Number(message, "remaining_seconds"))) : 0;
                banUpdatedAt = Runtime::Now();
                permanentBan = banned && (message.value("permanent", banUntil.empty()));
            }
            else if (kind == "role") {
                std::scoped_lock guard(lock);
                role = static_cast<int>(Number(message, "role"));
            } else if (kind == "announcement") {
                const std::string title = Text(message, "title");
                const std::string body = Text(message, "message");
                if (!body.empty()) Runtime::Notify(title.empty() ? "Blooded.AC" : title, body);
            } else if (kind == "online") {
                std::scoped_lock guard(lock);
                count = static_cast<int>(Number(message, "n"));
            }
        }

        void Lose(const std::string& reason) {
            std::map<int, Answer> lost;
            {
                std::scoped_lock guard(lock);
                connected = false;
                status = reason;
                count = 0;
                members.clear();
                blackholes.clear();
                outbox.clear();
                lost.swap(waiting);
            }
            for (auto& [id, answer] : lost) Runtime::Post([answer = std::move(answer)] { answer(json::object({{"error", "The connection was lost"}})); });
        }

        void Talk(double& wait) {
            SetStatus("Connecting");
            Net::Link link(kServer, "/ac/api/ws?t=" + Ticket());
            const std::string key = OwnerKey();
            std::string name;
            {
                std::scoped_lock guard(lock);
                name = displayName;
            }
            json hello = {{"t", "hello"}, {"ver", kVersion}, {"watch", true}, {"name", name}};
            if (!key.empty()) hello["owner"] = key;
            link.Send(hello.dump());
            {
                std::scoped_lock guard(lock);
                announcedDisplayName = name;
            }
            bool claimed = !key.empty();
            Place told;
            double nextPing = Runtime::Now() + kPingGap;
            double nextBanCheck = Runtime::Now() + 5.0;
            double nextRoomRefresh = Runtime::Now() + 5.0;
            while (true) {
                for (const std::string& text : link.Receive()) {
                    Handle(text, claimed);
                    if (!Connected()) continue;
                    claimed = false;
                    wait = kFirstWait;
                }
                const double now = Runtime::Now();
                if (now - link.LastHeard() > kSilence) throw std::runtime_error("The connection went quiet");
                if (now >= nextPing) {
                    nextPing = now + kPingGap;
                    link.Ping();
                }
                if (now >= nextBanCheck) {
                    nextBanCheck = now + 5.0;
                    link.Send(json({{"t", "ban_check"}}).dump());
                }
                if (!Connected()) continue;
                if (now >= nextRoomRefresh) {
                    nextRoomRefresh = now + 5.0;
                    Place current;
                    {
                        std::scoped_lock guard(lock);
                        current = wanted;
                    }
                    link.Send(json({{"t", "room"}, {"room", current.room}, {"id", current.id}}).dump());
                }
                std::deque<std::string> messages;
                {
                    std::scoped_lock guard(lock);
                    messages.swap(outbox);
                    if (!(wanted == told)) {
                        told = wanted;
                        members.clear();
                        messages.push_front(json({{"t", "room"}, {"room", told.room}, {"id", told.id}}).dump());
                    }
                }
                for (const std::string& message : messages) link.Send(message);
            }
        }

        void Rest(double seconds) {
            std::unique_lock guard(lock);
            changed.wait_for(guard, std::chrono::duration<double>(seconds));
        }

        void Run() {
            std::mt19937 random{std::random_device{}()};
            double wait = kFirstWait;
            while (true) {
                try {
                    Talk(wait);
                    Lose("Off");
                    continue;
                } catch (const Refused& problem) {
                    wait = kRefusedWait;
                    Lose(problem.what());
                } catch (const std::exception& problem) {
                    Lose("Can't reach the server");
                    std::ofstream(Config::Folder() / "online.txt", std::ios::trunc) << problem.what() << "\n";
                }
                Rest(wait * std::uniform_real_distribution(0.75, 1.25)(random));
                wait = std::min(wait * 2.0, kLongestWait);
            }
        }

        void Ask(json question, Answer answer) {
            {
                std::scoped_lock guard(lock);
                if (connected) {
                    question["seq"] = ++nextQuestion;
                    waiting.emplace(nextQuestion, std::move(answer));
                    outbox.push_back(question.dump(-1, ' ', false, json::error_handler_t::replace));
                    return;
                }
            }
            answer(json::object({{"error", "You are not online"}}));
        }
    }

    void Tick(const std::string& room, std::uint32_t id, const std::string& name) {
        static bool started = false;
        if (!started) {
            started = true;
            std::thread(Run).detach();
        }
        std::scoped_lock guard(lock);
        displayName = name;
        if (connected && announcedDisplayName != name) {
            outbox.push_back(json({{"t", "profile"}, {"name", name}}).dump());
            announcedDisplayName = name;
        }
        const Place next = id == 0 || room.empty() ? Place{} : Place{room, id};
        if (!(wanted == next)) blackholes.clear();
        wanted = next;
    }

    bool Connected() {
        std::scoped_lock guard(lock);
        return connected;
    }

    int Count() {
        std::scoped_lock guard(lock);
        return connected ? count : 0;
    }

    int Role() {
        std::scoped_lock guard(lock);
        return connected ? role : 0;
    }

    std::string Status() {
        std::scoped_lock guard(lock);
        return status;
    }

    int Build() { return BLOODED_BUILD; }

    int NewestBuild() {
        std::scoped_lock guard(lock);
        return newest;
    }

    bool Outdated() { return Build() > 0 && NewestBuild() > Build(); }

    bool Banned() { std::scoped_lock guard(lock); return banned; }
    std::string BanReason() { std::scoped_lock guard(lock); return banReason; }
    std::string BanUntil() { std::scoped_lock guard(lock); return banUntil; }
    bool PermanentBan() { std::scoped_lock guard(lock); return permanentBan; }
    int BanRemainingSeconds() {
        std::scoped_lock guard(lock);
        return banned && !permanentBan ? std::max(0, banRemaining - static_cast<int>(Runtime::Now() - banUpdatedAt)) : 0;
    }

    std::map<std::uint32_t, int> Room() {
        std::scoped_lock guard(lock);
        return members;
    }

    int RoomCount() {
        std::scoped_lock guard(lock);
        return connected ? static_cast<int>(members.size()) : 0;
    }

    void SetBlackHole(bool active, float x, float y, float z, float size, int phase) {
        std::scoped_lock guard(lock);
        if (!connected || wanted.id == 0) return;
        const double now = Runtime::Now();
        if (active && now < nextBlackHoleSend) return;
        nextBlackHoleSend = now + 0.1;
        outbox.push_back(json({{"t", "blackhole"}, {"active", active}, {"x", x}, {"y", y}, {"z", z},
                               {"size", size}, {"phase", phase}}).dump());
    }

    std::map<std::uint32_t, BlackHoleState> BlackHoles() {
        std::scoped_lock guard(lock);
        return blackholes;
    }

    void SaveBuild(const std::string& name, const std::string& data, Saved done) {
        Ask({{"t", "build_save"}, {"name", name}, {"data", data}}, [done = std::move(done)](const json& answer) {
            if (Worked(answer)) done(true, Text(Part(answer, "data"), "code"));
            else done(false, Problem(answer));
        });
    }

    void FindBuild(const std::string& code, Found done) {
        Ask({{"t", "build_get"}, {"code", code}}, [done = std::move(done)](const json& answer) {
            const json data = Part(answer, "data");
            if (Worked(answer)) done(true, Text(data, "name"), Text(data, "data"));
            else done(false, Problem(answer), "");
        });
    }

    void DeleteBuild(const std::string& code) {
        Ask({{"t", "build_delete"}, {"code", code}}, [](const json&) {});
    }
}
