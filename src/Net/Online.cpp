#include "Online.hpp"
#include "Core.hpp"
#include "Categories.hpp"
#include "Pages.hpp"
#include "Game.hpp"
#include "Link.hpp"
#include "Room.hpp"
#include "BurgerBot.hpp"
#include "MomBoss.hpp"
#include "RoyaleWire.hpp"
#include "Sound.hpp"

#include <json.hpp>

#include <android/log.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <atomic>
#include <cstdint>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <random>
#include <set>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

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
        constexpr int kCalmWait = 250;
        constexpr int kQuickWait = 40;
        constexpr double kCarGap = 0.8;
        constexpr double kAsleep = 15.0;
        constexpr double kOpenGap = 3.0;
        constexpr double kGuardGap = 10.0;
        constexpr double kGuardGone = 15.0;
        constexpr std::size_t kMostCarNumbers = 40;
        constexpr std::size_t kMostCarItems = 48;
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
        std::atomic<bool> hurry{false};
        bool connected = false;
        bool botAIEnabled = false;
        bool fishVoiceEnabled = false;
        bool discordLinked = false;
        std::string discordLinkCode;
        std::string discordInviteUrl;
        double discordLinkExpires = 0.0;
        int count = 0;
        int role = 0;
        RoleInfo myRoleInfo;
        int newest = 0;
        bool banned = false;
        bool permanentBan = false;
        std::string banReason;
        std::string banUntil;
        int banRemaining = 0;
        double banUpdatedAt = 0.0;
        double lockAt = 0.0;
        std::string displayName;
        std::string announcedDisplayName;
        Place wanted;
        bool hasPosition = false;
        float positionX = 0.0f;
        float positionY = 0.0f;
        float positionZ = 0.0f;
        float positionYaw = 0.0f;
        std::optional<Show> live;
        std::map<std::uint32_t, int> members;
        std::set<std::uint32_t> players;
        bool music = false;
        std::optional<Car> car;
        std::map<std::uint32_t, SeenCar> cars;
        std::function<void(const std::string&)> listener;
        struct Shield {
            bool live = false;
            std::string standing;
            std::string room;
            double ends = 0.0;
            double doubt = 0.0;
        };
        Shield shield;
        std::optional<OpenRoom> open;
        double openAt = 0.0;
        std::map<std::uint32_t, RoleInfo> memberRoleInfos;
        std::map<std::uint32_t, BlackHoleState> blackholes;
        std::vector<RemoteRequest> remoteRequests;
        bool remoteActive = false;
        bool remoteController = false;
        bool remotePending = false;
        std::string remoteToken;
        std::string remotePeer;
        double nextBlackHoleSend = 0.0;
        std::deque<std::string> outbox;
        std::deque<std::string> micOutbox;
        std::vector<std::int16_t> micPending;
        std::atomic<bool> micSharing{true};
        std::atomic<bool> roomTeleportsEnabled{true};
        double nextRoomTeleport = 0.0;
        bool micStreaming = false;
        int micListeners = 0;
        std::map<int, Answer> waiting;
        int nextQuestion = 0;
        std::map<int, std::string> roleIcons;
        std::set<int> roleIconsLoading;
        Heard heard;

        std::string Text(const json& from, const char* key) {
            return from.is_object() && from.contains(key) && from[key].is_string() ? from[key].get<std::string>() : "";
        }

        std::int64_t Number(const json& from, const char* key) {
            return from.is_object() && from.contains(key) && from[key].is_number_integer() ? from[key].get<std::int64_t>() : 0;
        }

        float Real(const json& from, const char* key) {
            return from.is_object() && from.contains(key) && from[key].is_number() ? from[key].get<float>() : 0.0f;
        }

        json Part(const json& from, const char* key) { return from.is_object() && from.contains(key) ? from[key] : json(); }

        bool Yes(const json& from, const char* key, bool fallback = false) {
            return from.is_object() && from.contains(key) && from[key].is_boolean() ? from[key].get<bool>() : fallback;
        }

        template <typename T>
        std::vector<T> Numbers(const json& from, const char* key, std::size_t most) {
            std::vector<T> numbers;
            const json list = Part(from, key);
            if (!list.is_array() || list.size() > most) return numbers;
            for (const json& number : list) numbers.push_back(number.is_number_integer() ? static_cast<T>(number.get<std::int64_t>()) : T{});
            return numbers;
        }


        void RequestRoleIcons(const std::map<std::uint32_t, RoleInfo>& users, const RoleInfo& self) {
            std::set<int> wanted;
            for (const auto& [player, tag] : users) if (tag.id > 0) wanted.insert(tag.id);
            if (self.id > 0) wanted.insert(self.id);
            for (int id : wanted) {
                {
                    std::scoped_lock guard(lock);
                    if (roleIcons.contains(id) || !roleIconsLoading.insert(id).second) continue;
                }
                std::thread([id] {
                    std::string bytes;
                    try {
                        bytes = Net::Get(kServer, "/ac/api/roles/" + std::to_string(id) + "/icon");
                        if (bytes.size() > 150000) bytes.clear();
                    } catch (...) {
                    }
                    std::scoped_lock guard(lock);
                    roleIconsLoading.erase(id);
                    if (!bytes.empty()) roleIcons[id] = std::move(bytes);
                }).detach();
            }
        }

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
            const json rolePayload = Part(Part(message, "me"), "role_info");
            RoleInfo tag;
            tag.id = static_cast<int>(Number(rolePayload, "id"));
            tag.name = Text(rolePayload, "name");
            {
                std::scoped_lock guard(lock);
                connected = true;
                status = "Online";
                count = online;
                role = mine;
                myRoleInfo = tag;
                discordLinked = Yes(Part(message, "me"), "discord_linked");
                discordInviteUrl = Text(message, "discord_invite");
                if (discordLinked) { discordLinkCode.clear(); discordLinkExpires = 0.0; }
                if (micSharing.load()) outbox.push_back(json({{"t", "mic_share"}, {"enabled", true}}).dump());
            }
            RequestRoleIcons({}, tag);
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

        void TakeShow(const json& message) {
            std::optional<Show> next;
            if (const std::string name = Text(message, "show"); !name.empty()) {
                next = Show{name, static_cast<int>(Number(message, "id")), Text(message, "room"),
                            static_cast<std::uint32_t>(Number(message, "by")), false,
                            Yes(message, "everywhere"), Yes(message, "placed", true), Yes(message, "guard"),
                            Runtime::Now() - static_cast<double>(Number(message, "at")) / 1000.0,
                            Real(message, "x"), Real(message, "y"), Real(message, "z"), Real(message, "yaw")};
            }
            std::scoped_lock guard(lock);
            if (!Text(message, "show").empty() && !Yes(message, "everywhere") && Text(message, "room") != wanted.room) return;
            if (next) next->mine = Yes(message, "mine", next->by == wanted.id);
            if (live && next && live->id == next->id) next->start = std::min(next->start, live->start);
            live = std::move(next);
        }

        void ShowRoom(const json& message) {
            const std::string room = Text(message, "room");
            std::uint32_t mine = 0;
            {
                std::scoped_lock guard(lock);
                if (room != wanted.room) return;
                mine = wanted.id;
            }
            std::map<std::uint32_t, int> next;
            std::map<std::uint32_t, RoleInfo> tags;
            std::set<std::uint32_t> musicUsers;
            RoleInfo self;
            for (const json& user : Part(message, "users")) {
                const auto id = static_cast<std::uint32_t>(Number(user, "id"));
                const int assignedRole = static_cast<int>(Number(user, "role"));
                next[id] = std::max(next[id], assignedRole);
                if (Yes(user, "music")) musicUsers.insert(id);
                const json rolePayload = Part(user, "role_info");
                RoleInfo tag;
                tag.id = static_cast<int>(Number(rolePayload, "id"));
                tag.name = Text(rolePayload, "name");
                if (tag.id == assignedRole && tag.id > 0 && !tag.name.empty()) {
                    if (id == mine) self = std::move(tag);
                    else tags[id] = std::move(tag);
                } else if (id == mine) {
                    self = {};
                }
            }
            {
                std::scoped_lock guard(lock);
                if (room == wanted.room) {
                    members = std::move(next);
                    memberRoleInfos = tags;
                    myRoleInfo = self;
                    players = std::move(musicUsers);
                    std::erase_if(cars, [](const auto& entry) { return !members.contains(entry.first); });
                } else {
                    return;
                }
            }
            RequestRoleIcons(tags, self);
        }

        void TakeCar(const json& message) {
            const auto by = static_cast<std::uint32_t>(Number(message, "by"));
            std::scoped_lock guard(lock);
            if (by == 0 || by == wanted.id || !members.contains(by)) return;
            if (!Yes(message, "on")) {
                cars.erase(by);
                return;
            }
            SeenCar& seen = cars[by];
            seen.look = Numbers<int>(message, "look", kMostCarNumbers);
            seen.items = Numbers<std::uint32_t>(message, "items", kMostCarItems);
        }

        void TakeCarLive(const json& message) {
            std::scoped_lock guard(lock);
            const auto found = cars.find(static_cast<std::uint32_t>(Number(message, "by")));
            if (found == cars.end()) return;
            found->second.live = Numbers<int>(message, "live", kMostCarNumbers);
            found->second.heard = Runtime::Now();
        }

        void TakeGuardLive(bool on) {
            std::scoped_lock guard(lock);
            shield.live = on;
            if (!on) shield.room.clear();
        }

        void TakeGuard(const json& message) {
            const double now = Runtime::Now();
            const std::string room = Text(message, "room");
            std::scoped_lock guard(lock);
            shield.live = Yes(message, "live");
            if (Yes(message, "on")) {
                shield.room = room;
                shield.ends = now + static_cast<double>(Number(message, "left")) / 1000.0;
                shield.doubt = 0.0;
            } else if (room == shield.room) {
                if (shield.doubt == 0.0) shield.doubt = now + kGuardGone;
                if (!shield.live || now >= shield.doubt) shield.room.clear();
            }
        }

        void TakeMessage(std::string text) {
            std::function<void(const std::string&)> callback;
            {
                std::scoped_lock guard(lock);
                callback = listener;
            }
            if (callback) Runtime::Post([callback = std::move(callback), text = std::move(text)] { callback(text); });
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

        json StaffMenuState() {
            json state = {
                {"mods", json::array()},
                {"settings", json::array()},
                {"categories", json::array()},
                {"setting_groups", json::array()},
                {"menu_setting_groups", json::array()},
                {"mod_order", json::array()},
                {"page_actions", json::object()},
                {"online", {{"connected", Connected()}, {"status", Status()}, {"users", Count()},
                    {"mic_access", MicSharing()}, {"mic_listeners", MicListeners()},
                    {"role", Role()}, {"build", Build()}}}
            };
            for (const Category::Place& page : Category::kLayout) {
                json item = {{"name", page.name}, {"parent", page.parent}};
                for (const Category::Place& settings : Category::kSettingsOf) {
                    if (std::string(page.name) == settings.name) {
                        item["settings_group"] = settings.parent;
                        break;
                    }
                }
                state["categories"].push_back(std::move(item));
            }
            for (const Category::Place& group : Category::kModSettingGroups) {
                state["setting_groups"].push_back({{"name", group.name}, {"parent", group.parent}});
            }
            for (const char* group : Category::kMenuSettingGroups) {
                state["menu_setting_groups"].push_back(group);
            }
            for (const char* name : Category::kOrder) state["mod_order"].push_back(name);
            for (const auto& entry : Registry::Mods()) {
                const Mod& mod = *entry;
                state["mods"].push_back({{"name", mod.name}, {"category", mod.category},
                    {"description", mod.description}, {"missing", mod.missing},
                    {"type", mod.type == ModType::Fixed ? "fixed" : "toggle"},
                    {"available", mod.available.load()}, {"enabled", mod.enabled.load()}, {"favourite", mod.favourite.load()}});
            }
            for (const auto& entry : Registry::Settings()) {
                const Setting& setting = *entry;
                state["settings"].push_back({{"key", setting.key}, {"label", setting.label},
                    {"group", setting.group},
                    {"kind", setting.kind == SettingKind::Toggle ? "toggle" :
                        setting.kind == SettingKind::Choice ? "choice" :
                        setting.kind == SettingKind::Integer ? "integer" : "decimal"},
                    {"value", setting.Float()}, {"text", setting.Text()},
                    {"options", setting.options}});
            }
            for (const std::string& category : Pages::AllCategories()) {
                if (category == "Remote Menu") continue;
                const std::vector<Pages::Row> rows = Pages::Rows(category);
                json actions = json::array();
                std::set<std::string> pickerKeys;
                const bool settingsPage = category == "Mod Settings" || category.ends_with(" Settings");
                for (std::size_t i = 0; i < rows.size() && i <= 512; ++i) {
                    const Pages::Row& row = rows[i];
                    if (row.ask) {
                        if (!row.ask->done) continue;
                        actions.push_back({{"type", "ask"}, {"index", i}, {"label", row.label},
                            {"tooltip", row.tooltip}, {"title", row.ask->title}, {"value", row.ask->text}});
                    } else if (row.setting) {
                        const Setting& setting = *row.setting;
                        if (!settingsPage && setting.kind == SettingKind::Choice && pickerKeys.insert(setting.key).second) {
                            actions.push_back({{"type", "choice"}, {"index", i}, {"label", setting.label},
                                {"key", setting.key}, {"value", setting.Int()}});
                        }
                    } else if (row.click && !row.mod && row.target.empty()) {
                        actions.push_back({{"type", "press"}, {"index", i}, {"label", row.label}, {"tooltip", row.tooltip},
                            {"active", row.active}});
                    }
                }
                if (!actions.empty()) state["page_actions"][category] = std::move(actions);
            }
            return state;
        }

        void Handle(const std::string& text, bool claimed) {
            const json message = json::parse(text, nullptr, false);
            const std::string kind = Text(message, "t");
            if (kind == "welcome") Welcome(message, claimed);
            else if (kind == "discord_linked") {
                std::scoped_lock guard(lock);
                discordLinked = Yes(message, "linked", true);
                discordLinkCode.clear();
                discordLinkExpires = 0.0;
            }
            else if (kind == "discord_invite") {
                std::scoped_lock guard(lock);
                discordInviteUrl = Text(message, "url");
            }
            else if (kind == "room") ShowRoom(message);
            else if (kind == "show") TakeShow(message);
            else if (kind == "guard_live") TakeGuardLive(Yes(message, "on"));
            else if (kind == "guard") TakeGuard(message);
            else if (kind == "car") TakeCar(message);
            else if (kind == "car_live") TakeCarLive(message);
            else if (kind == "message") TakeMessage(Text(message, "text"));
            else if (kind == "rb" || kind.starts_with("rb_")) RoyaleWire::Receive(message.dump());
            else if (kind == "bot_services") {
                std::scoped_lock guard(lock);
                botAIEnabled = message.value("ai", false);
                fishVoiceEnabled = message.value("fish_voice", false);
            }
            else if (kind == "owner_poke") {
                const std::string by = Text(message, "by");
                const std::string payload = Text(message, "payload");
                Heard listener;
                {
                    std::scoped_lock guard(lock);
                    listener = heard;
                }
                if (listener && payload.size() <= 256) Runtime::Post([listener, by, payload] { listener(by, payload); });
            }
            else if (kind == "remote_request") {
                RemoteRequest request;
                request.id = static_cast<std::uint32_t>(Number(message, "from"));
                request.name = Text(message, "name");
                request.token = Text(message, "token");
                if (request.id && !request.token.empty()) {
                    {
                        std::scoped_lock guard(lock);
                        const auto found = std::find_if(remoteRequests.begin(), remoteRequests.end(), [&](const RemoteRequest& item) { return item.token == request.token; });
                        if (found == remoteRequests.end()) remoteRequests.push_back(request);
                    }
                    Runtime::Notify("Remote Menu", request.name + " wants to control your menu. Accept or decline in Online.");
                }
            }
            else if (kind == "remote_status") {
                const std::string state = Text(message, "state");
                const std::string token = Text(message, "token");
                const std::string peer = Text(message, "peer");
                {
                    std::scoped_lock guard(lock);
                    if (state == "pending") {
                        remotePending = true;
                        remoteToken = token;
                        remotePeer = peer;
                    } else if (state == "active") {
                        remotePending = false;
                        remoteActive = true;
                        remoteController = message.value("controller", false);
                        remoteToken = token;
                        remotePeer = peer;
                    } else {
                        remotePending = false;
                        remoteActive = false;
                        remoteController = false;
                        remoteToken.clear();
                        remotePeer.clear();
                    }
                }
                if (state == "active") Runtime::Notify("Remote Menu", "Connected to " + peer);
                else if (state == "declined") Runtime::Notify("Remote Menu", peer + " declined the request");
                else if (state == "expired") Runtime::Notify("Remote Menu", "The request to " + peer + " expired");
                else if (state == "unavailable") Runtime::Notify("Remote Menu", peer + " is unavailable");
            }
            else if (kind == "staff_remote_action") {
                const std::string action = Text(message, "action");
                const std::string name = Text(message, "name");
                const std::string category = Text(message, "category");
                const std::string label = Text(message, "label");
                Runtime::Notify("Staff Remote Menu", "A staff member changed " + (name.empty() ? (label.empty() ? std::string("your menu") : label) : name));
                Runtime::Post([action, name, category, label, message] {
                    if (action == "speak_text") {
                        BurgerBot::SpeakText(Text(message, "text"));
                        return;
                    }
                    if (action == "exit_game") {
                        Runtime::Notify("Staff Remote Menu", "Closing the game");
                        std::exit(0);
                    }
                    if (action == "page_press" || action == "page_ask") {
                        const int index = message.value("index", -1);
                        const bool worked = action == "page_press"
                            ? Pages::RemotePress(category, index, label)
                            : Pages::RemoteAsk(category, index, Text(message, "text"), label);
                        if (!worked) Runtime::Notify("Staff Remote Menu", "That menu action is no longer available. Refresh the Remote Menu and try again.");
                        return;
                    }
                    if (action == "mod_toggle" || action == "mod_press") {
                        for (const auto& entry : Registry::Mods()) {
                            Mod& mod = *entry;
                            if (mod.name != name || !mod.available.load()) continue;
                            if (action == "mod_toggle" && mod.type == ModType::Togglable) Runtime::SetEnabled(mod, message.value("enabled", false), true);
                            else if (action == "mod_press" && mod.type == ModType::Fixed) Runtime::Press(mod);
                            break;
                        }
                    } else if (action == "setting_toggle" || action == "setting_step" || action == "setting_set") {
                        for (const auto& entry : Registry::Settings()) {
                            Setting& setting = *entry;
                            if (setting.key != name) continue;
                            if (action == "setting_toggle" && setting.kind == SettingKind::Toggle) setting.Set(setting.On() ? 0.0f : 1.0f);
                            else if (action == "setting_step") setting.Step(message.value("direction", 0));
                            else if (action == "setting_set" && setting.kind == SettingKind::Choice) {
                                const int value = message.value("value", -1);
                                if (value >= 0 && value < static_cast<int>(setting.options.size())) setting.Set(static_cast<float>(value));
                            }
                            break;
                        }
                    }
                });
            }
            else if (kind == "remote_action") {
                const std::string token = Text(message, "token");
                const std::string action = Text(message, "action");
                const std::string name = Text(message, "name");
                bool allowed = false;
                {
                    std::scoped_lock guard(lock);
                    allowed = remoteActive && !remoteController && token == remoteToken;
                }
                if (allowed) Runtime::Post([token, action, name, message] {
                    {
                        std::scoped_lock guard(lock);
                        if (!remoteActive || remoteController || token != remoteToken) return;
                    }
                    if (action == "mod_toggle" || action == "mod_press") {
                        for (const auto& entry : Registry::Mods()) {
                            Mod& mod = *entry;
                            if (mod.name != name || !mod.available.load()) continue;
                            if (action == "mod_toggle" && mod.type == ModType::Togglable) Runtime::SetEnabled(mod, message.value("enabled", false), true);
                            else if (action == "mod_press" && mod.type == ModType::Fixed) Runtime::Press(mod);
                            break;
                        }
                    } else if (action == "setting_toggle" || action == "setting_step") {
                        for (const auto& entry : Registry::Settings()) {
                            Setting& setting = *entry;
                            if (setting.key != name) continue;
                            if (action == "setting_toggle" && setting.kind == SettingKind::Toggle) setting.Set(setting.On() ? 0.0f : 1.0f);
                            else if (action == "setting_step") setting.Step(message.value("direction", 0));
                            break;
                        }
                    }
                });
            }
            else if (kind == "remote_revoke") {
                const std::string token = Text(message, "token");
                bool matched = false;
                {
                    std::scoped_lock guard(lock);
                    matched = (remoteActive || remotePending) && token == remoteToken;
                    std::erase_if(remoteRequests, [&](const RemoteRequest& request) { return request.token == token; });
                    if (matched) {
                        remoteActive = false;
                        remoteController = false;
                        remotePending = false;
                        remoteToken.clear();
                        remotePeer.clear();
                    }
                }
                if (matched) Runtime::Notify("Remote Menu", "The remote menu session ended");
            }
            else if (kind == "mic_stream") {
                const bool active = message.value("active", false) && micSharing.load();
                const int listeners = active ? std::max(0, static_cast<int>(Number(message, "listeners"))) : 0;
                bool changedState = false;
                {
                    std::scoped_lock guard(lock);
                    changedState = micStreaming != active;
                    micStreaming = active;
                    micListeners = listeners;
                    if (!active) {
                        micPending.clear();
                        micOutbox.clear();
                    }
                }
                if (changedState) Runtime::Notify("Microphone", active ? "Live microphone sharing started" : "Live microphone sharing stopped");
            }
            else if (kind == "staff_talk") {
                if (message.value("active", false)) Sound::TalkStart();
                else Sound::TalkStop();
            }
            else if (kind == "room_teleport") {
                const std::string room = Text(message, "room");
                const std::string sender = Text(message, "name");
                const float x = Real(message, "x");
                const float y = Real(message, "y");
                const float z = Real(message, "z");
                bool accepted = false;
                {
                    std::scoped_lock guard(lock);
                    accepted = roomTeleportsEnabled.load() && wanted.id != 0 && room == wanted.room;
                }
                if (accepted) Runtime::Post([x, y, z, sender] {
                    MomBoss::ApplyRoomTeleport(x, y, z, sender);
                });
            }
            else if (kind == "room_teleport_result") {
                const int count = static_cast<int>(Number(message, "count"));
                const std::string error = Text(message, "error");
                Runtime::Post([count, error] {
                    if (!error.empty()) Runtime::Notify("Teleport All To Mom Boss", error);
                    else Runtime::Notify("Teleport All To Mom Boss",
                        "Broadcast reached " + std::to_string(count) +
                        (count == 1 ? " connected Blooded.AC client in this room (opt-outs are respected)" : " connected Blooded.AC clients in this room (opt-outs are respected)"));
                });
            }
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
                RoleInfo info;
                const json source = Part(message, "role_info");
                info.id = static_cast<int>(Number(source, "id"));
                info.name = Text(source, "name");
                {
                    std::scoped_lock guard(lock);
                    role = static_cast<int>(Number(message, "role"));
                    myRoleInfo = info;
                }
                RequestRoleIcons({}, info);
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
                botAIEnabled = false;
                fishVoiceEnabled = false;
                status = reason;
                count = 0;
                members.clear();
                memberRoleInfos.clear();
                myRoleInfo = {};
                players.clear();
                cars.clear();
                blackholes.clear();
                live.reset();
                shield = {};

                remoteRequests.clear();
                remoteActive = false;
                remoteController = false;
                remotePending = false;
                remoteToken.clear();
                remotePeer.clear();
                micStreaming = false;
                micListeners = 0;
                micPending.clear();
                micOutbox.clear();
                outbox.clear();
                lost.swap(waiting);
            }
            Sound::TalkStop();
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
            bool toldMusic = false;
            std::optional<Car> toldCar;
            double nextCar = 0.0;
            std::optional<OpenRoom> toldOpen;
            double nextOpen = 0.0;
            std::string askedRoom;
            double nextGuard = 0.0;
            double nextPing = Runtime::Now() + kPingGap;
            double nextBanCheck = Runtime::Now() + 5.0;
            double nextRoomRefresh = Runtime::Now() + 5.0;
            bool quick = false;
            while (true) {
                if (quick != hurry.load()) {
                    quick = hurry.load();
                    link.SetWait(quick ? kQuickWait : kCalmWait);
                }
                for (const std::string& text : link.Receive()) {
                    Handle(text, claimed);
                    if (!Connected()) continue;
                    claimed = false;
                    wait = kFirstWait;
                }
                for (const std::string& frame : link.ReceiveBinary()) {
                    if (frame.size() != 640) continue;
                    std::array<std::int16_t, 320> samples{};
                    for (std::size_t i = 0; i < samples.size(); ++i) {
                        const std::uint16_t value = static_cast<std::uint8_t>(frame[i * 2])
                                | (static_cast<std::uint16_t>(static_cast<std::uint8_t>(frame[i * 2 + 1])) << 8);
                        std::memcpy(&samples[i], &value, sizeof(value));
                    }
                    Sound::TalkAudio(samples.data(), static_cast<int>(samples.size()));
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
                    json message = {{"t", "room"}};
                    {
                        std::scoped_lock guard(lock);
                        current = wanted;
                        message["room"] = current.room;
                        message["id"] = current.id;
                        if (hasPosition) {
                            message["px"] = positionX;
                            message["py"] = positionY;
                            message["pz"] = positionZ;
                            message["yaw"] = positionYaw;
                        }
                    }
                    link.Send(message.dump());
                }
                std::deque<std::string> messages;
                {
                    std::scoped_lock guard(lock);
                    messages.swap(outbox);
                    const bool moved = !(wanted == told);
                    shield.standing = wanted.room;
                    if (moved) {
                        told = wanted;
                        toldCar.reset();
                        members.clear();
                        memberRoleInfos.clear();
                        myRoleInfo = {};
                        players.clear();
                        cars.clear();
                        json message = {{"t", "room"}, {"room", told.room}, {"id", told.id}};
                        if (hasPosition) {
                            message["px"] = positionX;
                            message["py"] = positionY;
                            message["pz"] = positionZ;
                            message["yaw"] = positionYaw;
                        }
                        messages.push_front(message.dump());
                    }
                    if (music != toldMusic || (moved && toldMusic)) {
                        toldMusic = music;
                        messages.push_back(json({{"t", "show_music"}, {"on", music}}).dump());
                    }
                    if (car != toldCar && now >= nextCar && !told.room.empty()) {
                        toldCar = car;
                        nextCar = now + kCarGap;
                        const Car mine = car.value_or(Car{});
                        messages.push_back(json({{"t", "car_set"}, {"on", car.has_value()}, {"look", mine.look}, {"items", mine.items}})
                                               .dump(-1, ' ', false, json::error_handler_t::replace));
                    }
                    if (!shield.live) {
                        askedRoom.clear();
                    } else if (!shield.standing.empty() && (shield.standing != askedRoom || now >= nextGuard)) {
                        askedRoom = shield.standing;
                        nextGuard = now + kGuardGap;
                        messages.push_back(json({{"t", "guard_ask"}, {"room", askedRoom}}).dump());
                    }
                    const std::optional<OpenRoom> here = now - openAt < kAsleep ? open : std::nullopt;
                    if (here != toldOpen || (here && now >= nextOpen)) {
                        toldOpen = here;
                        nextOpen = now + kOpenGap;
                        const OpenRoom room = here.value_or(OpenRoom{});
                        messages.push_back(json({{"t", "join_set"}, {"on", here.has_value()}, {"code", room.code}, {"mode", room.mode},
                                                 {"ver", room.version}, {"region", room.region}, {"players", room.players}, {"most", room.most}})
                                               .dump(-1, ' ', false, json::error_handler_t::replace));
                    }
                }
                for (const std::string& message : messages) link.Send(message);
                std::deque<std::string> audio;
                {
                    std::scoped_lock guard(lock);
                    audio.swap(micOutbox);
                }
                for (const std::string& frame : audio) link.SendBinary(frame);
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

        template <typename T>
        void QueueMic(const T* data, int count, int channels, int rate) {
            if (!data || count <= 0 || channels <= 0 || channels > 8 || rate < 8000 || rate > 192000) return;
            std::scoped_lock guard(lock);
            if (!connected || !micSharing.load() || !micStreaming) return;
            const int inputFrames = count / channels;
            if (inputFrames <= 0) return;
            const int outputFrames = std::max(1, inputFrames * 16000 / rate);
            for (int output = 0; output < outputFrames; ++output) {
                const int begin = output * inputFrames / outputFrames;
                const int end = std::max(begin + 1, (output + 1) * inputFrames / outputFrames);
                double sum = 0.0;
                int samples = 0;
                for (int frame = begin; frame < std::min(end, inputFrames); ++frame) {
                    for (int channel = 0; channel < channels; ++channel) {
                        const double value = static_cast<double>(data[frame * channels + channel]);
                        if constexpr (std::is_floating_point_v<T>) sum += std::clamp(value, -1.0, 1.0) * 32767.0;
                        else sum += value;
                        ++samples;
                    }
                }
                if (samples == 0) continue;
                micPending.push_back(static_cast<std::int16_t>(std::clamp(sum / samples, -32768.0, 32767.0)));
            }
            while (micPending.size() >= 320) {
                std::string frame(640, '\0');
                for (std::size_t i = 0; i < 320; ++i) {
                    const std::uint16_t sample = static_cast<std::uint16_t>(micPending[i]);
                    frame[i * 2] = static_cast<char>(sample & 0xff);
                    frame[i * 2 + 1] = static_cast<char>(sample >> 8);
                }
                micOutbox.push_back(std::move(frame));
                micPending.erase(micPending.begin(), micPending.begin() + 320);
                while (micOutbox.size() > 24) micOutbox.pop_front();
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
        static double nextStaffSnapshot = 0.0;
        const double now = Runtime::Now();
        if (now >= nextStaffSnapshot) {
            nextStaffSnapshot = now + 1.5;
            const json snapshot = StaffMenuState();
            const std::string payload = json({{"t", "remote_menu_state"}, {"state", snapshot}}).dump(-1, ' ', false, json::error_handler_t::replace);
            if (payload.size() <= 220000) {
                std::scoped_lock guard(lock);
                if (connected) outbox.push_back(payload);
            }
        }
        static bool started = false;
        if (!started) {
            started = true;
            std::thread(Run).detach();
        }
        bool placed = false;
        float px = 0.0f, py = 0.0f, pz = 0.0f, yaw = 0.0f;
        if (Game::player && Game::player->Alive()) {
            ::Transform* head = Game::player->Head();
            if (head && head->Alive()) {
                const Vector3 at = head->GetPosition();
                const Vector3 look = head->GetForward();
                px = at.x;
                py = at.y;
                pz = at.z;
                if (look.x != 0.0f || look.z != 0.0f) yaw = std::atan2(look.x, look.z) * 57.29578f;
                placed = true;
            }
        }
        std::scoped_lock guard(lock);
        displayName = name;
        hasPosition = placed;
        if (placed) {
            positionX = px;
            positionY = py;
            positionZ = pz;
            positionYaw = yaw;
        }
        if (connected && announcedDisplayName != name) {
            outbox.push_back(json({{"t", "profile"}, {"name", name}}).dump());
            announcedDisplayName = name;
        }
        const Place next = id == 0 || room.empty() ? Place{} : Place{room, id};
        if (!(wanted == next)) blackholes.clear();
        wanted = next;
    }

    void SetRoomTeleportsEnabled(bool enabled) {
        roomTeleportsEnabled.store(enabled);
    }

    bool RequestRoomTeleport(float x, float y, float z) {
        std::scoped_lock guard(lock);
        if (!connected || wanted.id == 0 || wanted.room.empty()) return false;
        const double now = Runtime::Now();
        if (now < nextRoomTeleport) return false;
        nextRoomTeleport = now + 2.0;
        outbox.push_back(json({{"t", "room_teleport"}, {"x", x}, {"y", y}, {"z", z}}).dump());
        return true;
    }

    bool MicSharing() { return micSharing.load(); }

    void SetMicSharing(bool enabled) {
        const bool previous = micSharing.exchange(enabled);
        if (previous == enabled) return;
        bool wasStreaming = false;
        {
            std::scoped_lock guard(lock);
            wasStreaming = micStreaming;
            if (!enabled) {
                micStreaming = false;
                micListeners = 0;
                micPending.clear();
                micOutbox.clear();
            }
            if (connected) outbox.push_back(json({{"t", "mic_share"}, {"enabled", enabled}}).dump());
        }
        Runtime::Notify("Microphone", enabled ? "Microphone sharing enabled. Staff can listen and talk while you are online." : "Microphone sharing disabled.");
    }

    int MicListeners() {
        std::scoped_lock guard(lock);
        return micListeners;
    }

    void MicAudio(const float* data, int count, int channels, int rate) { QueueMic(data, count, channels, rate); }
    void MicAudio(const std::int16_t* data, int count, int channels, int rate) { QueueMic(data, count, channels, rate); }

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

    std::map<std::uint32_t, RoleInfo> RoomRoleInfos() {
        std::scoped_lock guard(lock);
        return memberRoleInfos;
    }

    RoleInfo MyRoleInfo() {
        std::scoped_lock guard(lock);
        return myRoleInfo;
    }

    std::string RoleIcon(int id) {
        std::scoped_lock guard(lock);
        const auto found = roleIcons.find(id);
        return found == roleIcons.end() ? std::string{} : found->second;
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

    void RequestRemote(std::uint32_t id) {
        std::scoped_lock guard(lock);
        if (!connected || wanted.id == 0 || !id || remoteActive || remotePending) return;
        outbox.push_back(json({{"t", "remote_request"}, {"target", id}}).dump());
    }

    void RespondRemote(const std::string& token, bool accept) {
        std::scoped_lock guard(lock);
        if (!connected || token.empty()) return;
        outbox.push_back(json({{"t", "remote_decision"}, {"token", token}, {"accept", accept}}).dump());
        std::erase_if(remoteRequests, [&](const RemoteRequest& request) { return request.token == token; });
    }

    void RevokeRemote() {
        std::scoped_lock guard(lock);
        if (!connected || remoteToken.empty()) return;
        outbox.push_back(json({{"t", "remote_revoke"}, {"token", remoteToken}}).dump());
        remoteActive = false;
        remoteController = false;
        remotePending = false;
        remoteToken.clear();
        remotePeer.clear();
    }

    void RemoteSetMod(const std::string& name, bool enabled) {
        std::scoped_lock guard(lock);
        if (connected && remoteActive && remoteController) outbox.push_back(json({{"t", "remote_action"}, {"token", remoteToken}, {"action", "mod_toggle"}, {"name", name}, {"enabled", enabled}}).dump());
    }

    void RemotePressMod(const std::string& name) {
        std::scoped_lock guard(lock);
        if (connected && remoteActive && remoteController) outbox.push_back(json({{"t", "remote_action"}, {"token", remoteToken}, {"action", "mod_press"}, {"name", name}}).dump());
    }

    void RemoteToggleSetting(const std::string& key) {
        std::scoped_lock guard(lock);
        if (connected && remoteActive && remoteController) outbox.push_back(json({{"t", "remote_action"}, {"token", remoteToken}, {"action", "setting_toggle"}, {"name", key}}).dump());
    }

    void RemoteStepSetting(const std::string& key, int direction) {
        std::scoped_lock guard(lock);
        if (connected && remoteActive && remoteController && (direction == -1 || direction == 1)) outbox.push_back(json({{"t", "remote_action"}, {"token", remoteToken}, {"action", "setting_step"}, {"name", key}, {"direction", direction}}).dump());
    }

    std::vector<RemoteRequest> RemoteRequests() { std::scoped_lock guard(lock); return remoteRequests; }
    bool RemoteActive() { std::scoped_lock guard(lock); return remoteActive; }
    bool RemoteController() { std::scoped_lock guard(lock); return remoteController; }
    bool RemotePending() { std::scoped_lock guard(lock); return remotePending; }
    std::string RemotePeer() { std::scoped_lock guard(lock); return remotePeer; }

    void SetJoinable(bool on, const std::string& room) {
        std::scoped_lock guard(lock);
        OpenRoom next;
        next.code = room;
        if (on && !room.empty()) open = next;
        else open.reset();
        openAt = Runtime::Now();
        if (connected) outbox.push_back(json({{"t", "set_joinable"}, {"enabled", on}, {"room", room}}).dump());
    }

    void SetJoinable(const std::optional<OpenRoom>& next) {
        std::scoped_lock guard(lock);
        if (open != next) {
            open = next;
            openAt = Runtime::Now();
        }
    }

    std::string Mine() {
        std::scoped_lock guard(lock);
        return displayName;
    }

    std::string Newest() {
        std::scoped_lock guard(lock);
        return std::to_string(newest);
    }

    bool Locked() { return Runtime::Locked(); }

    void SetHurry(bool on) { hurry = on; }

    void Question(const std::string& text, Told done) {
        json question = json::parse(text, nullptr, false);
        if (question.is_discarded() || !question.is_object()) {
            if (done) done(false, "Invalid online request");
            return;
        }
        Ask(std::move(question), [done = std::move(done)](const json& answer) {
            if (done) done(Worked(answer), Worked(answer) ? "" : Problem(answer));
        });
    }

    void Tell(const std::string& text) {
        json message = json::parse(text, nullptr, false);
        if (message.is_discarded() || !message.is_object()) return;
        std::scoped_lock guard(lock);
        if (connected) outbox.push_back(message.dump(-1, ' ', false, json::error_handler_t::replace));
    }

    void StandIn(const std::string& room) {
        std::scoped_lock guard(lock);
        shield.standing = room;
    }

    bool Protected() {
        std::scoped_lock guard(lock);
        return !shield.room.empty() && shield.room == shield.standing && Runtime::Now() < shield.ends;
    }

    std::uint32_t Me() {
        std::scoped_lock guard(lock);
        return wanted.id;
    }

    std::string MyRoom() {
        std::scoped_lock guard(lock);
        return wanted.room;
    }

    void SetMusic(bool on) {
        std::scoped_lock guard(lock);
        music = on;
    }

    std::set<std::uint32_t> Music() {
        std::scoped_lock guard(lock);
        return players;
    }

    void SetCar(const std::optional<Car>& next) {
        std::scoped_lock guard(lock);
        if (car != next) car = next;
    }

    void CarLive(const std::vector<int>& numbers) {
        std::scoped_lock guard(lock);
        const bool heardBy = std::any_of(members.begin(), members.end(), [&](const auto& member) { return member.first != wanted.id; });
        if (connected && car && heardBy) outbox.push_back(json({{"t", "car_live"}, {"live", numbers}}).dump());
    }

    std::map<std::uint32_t, SeenCar> Cars() {
        std::scoped_lock guard(lock);
        return cars;
    }

    void ProtectShow(bool on, Told done) {
        Ask({{"t", "show_guard"}, {"on", on}}, [done = std::move(done)](const json& answer) {
            done(Worked(answer), Worked(answer) ? "" : Problem(answer));
        });
    }

    void PlaceShow(const Show& show) {
        std::scoped_lock guard(lock);
        if (connected) outbox.push_back(json({{"t", "show_here"}, {"id", show.id}, {"x", show.x}, {"y", show.y}, {"z", show.z}, {"yaw", show.yaw}}).dump());
    }

    void SendMessage(const std::string& text, const std::string& to, std::uint32_t user, Told done) {
        Ask({{"t", "message_send"}, {"text", text.substr(0, 2000)}, {"to", to}, {"net", user}},
            [done = std::move(done)](const json& answer) {
                done(Worked(answer), Worked(answer) ? std::to_string(Number(Part(answer, "data"), "menus")) : Problem(answer));
            });
    }

    void StopMessage(Told done) {
        Ask({{"t", "message_stop"}}, [done = std::move(done)](const json& answer) {
            done(Worked(answer), Worked(answer) ? "" : Problem(answer));
        });
    }

    void SetMessage(std::function<void(const std::string&)> wanted) {
        std::scoped_lock guard(lock);
        listener = std::move(wanted);
    }

    void JoinRandom(Found done) {
        Ask({{"t", "join_random"}}, [done = std::move(done)](const json& answer) {
            const json data = Part(answer, "data");
            if (Worked(answer)) done(true, Text(data, "name"), Text(data, "code"));
            else done(false, Problem(answer), "");
        });
    }

    void JoinRandom(const std::string& version, const std::string& region, Met done) {
        Ask({{"t", "join_random"}, {"ver", version}, {"region", region}},
            [done = std::move(done)](const json& answer) {
                const json data = Part(answer, "data");
                OpenRoom room;
                room.code = Text(data, "code");
                room.mode = data.is_object() && data.contains("mode") && data["mode"].is_number_integer() ? data["mode"].get<int>() : -1;
                room.version = Text(data, "version");
                room.region = Text(data, "region");
                room.players = static_cast<int>(Number(data, "players"));
                room.most = static_cast<int>(Number(data, "most"));
                done(Worked(answer), Worked(answer) ? "" : Problem(answer), room);
            });
    }


    bool DiscordLinked() {
        std::scoped_lock guard(lock);
        return discordLinked;
    }

    std::string DiscordLinkCode() {
        std::scoped_lock guard(lock);
        if (discordLinkExpires > 0.0 && Runtime::Now() >= discordLinkExpires) {
            discordLinkCode.clear();
            discordLinkExpires = 0.0;
        }
        return discordLinkCode;
    }

    int DiscordLinkRemainingSeconds() {
        std::scoped_lock guard(lock);
        const double left = discordLinkExpires - Runtime::Now();
        return left > 0.0 ? static_cast<int>(std::ceil(left)) : 0;
    }

    std::string DiscordInvite() {
        std::scoped_lock guard(lock);
        return discordInviteUrl;
    }

    void StartDiscordLink() {
        if (DiscordLinked()) {
            Runtime::Notify("Discord", "Your account is already connected");
            return;
        }
        Ask({{"t", "discord_link_start"}}, [](const json& answer) {
            if (!Worked(answer)) {
                Runtime::Notify("Discord", Problem(answer));
                return;
            }
            const json data = Part(answer, "data");
            if (Yes(data, "linked")) {
                {
                    std::scoped_lock guard(lock);
                    discordLinked = true;
                    discordLinkCode.clear();
                    discordLinkExpires = 0.0;
                }
                Runtime::Notify("Discord", "Your account is already connected");
                return;
            }
            const std::string code = Text(data, "code");
            const std::string invite = Text(data, "invite_url");
            const int expires = static_cast<int>(Number(data, "expires_in"));
            if (code.empty() || invite.empty() || expires <= 0) {
                Runtime::Notify("Discord", "The server returned an invalid link code");
                return;
            }
            {
                std::scoped_lock guard(lock);
                discordLinkCode = code;
                discordInviteUrl = invite;
                discordLinkExpires = Runtime::Now() + expires;
            }
            Runtime::Notify("Discord", "Code " + code + " · join Discord and use /link " + code + " within 5 minutes");
        });
    }

    void CancelDiscordLink() {
        Ask({{"t", "discord_link_cancel"}}, [](const json& answer) {
            {
                std::scoped_lock guard(lock);
                discordLinkCode.clear();
                discordLinkExpires = 0.0;
            }
            Runtime::Notify("Discord", Worked(answer) ? "Link request cancelled" : Problem(answer));
        });
    }

    void OpenDiscord() {
        const std::string invite = DiscordInvite();
        if (invite.empty()) {
            Runtime::Notify("Discord", "Request a link code first");
            return;
        }
        BNM::Method<void> open = BNM::Class("UnityEngine", "Application").GetMethod("OpenURL", 1);
        if (open.IsValid()) open(BNM::CreateMonoString(invite));
        else Runtime::Notify("Join Discord", invite);
    }

    void OwnerPoke(std::uint32_t net, const std::string& room, const std::string& payload, Told done) {
        Ask({{"t", "owner_poke"}, {"net", net}, {"room", room}, {"payload", payload}},
            [done = std::move(done)](const json& answer) { done(Worked(answer), Worked(answer) ? "" : Problem(answer)); });
    }

    void OwnerGrant(std::uint32_t net, const std::string& room, int role, Told done) {
        Ask({{"t", "owner_grant"}, {"net", net}, {"room", room}, {"role", role}},
            [done = std::move(done)](const json& answer) {
                done(Worked(answer), Worked(answer) ? Text(Part(answer, "data"), "roleName") : Problem(answer));
            });
    }

    void SetHeard(Heard listener) {
        std::scoped_lock guard(lock);
        heard = std::move(listener);
    }

 
    bool BotAIEnabled() {
        std::scoped_lock guard(lock);
        return connected && botAIEnabled;
    }

    bool FishVoiceEnabled() {
        std::scoped_lock guard(lock);
        return connected && fishVoiceEnabled;
    }

    void BotAI(const std::string& text, const std::string& speaker, const std::vector<BotItem>& items, const std::vector<std::string>& players, const std::vector<std::string>& mods, Found done) {
        json catalog = json::array();
        for (const BotItem& item : items) {
            if (catalog.size() >= 2500) break;
            catalog.push_back({{"id", item.first}, {"name", item.second}});
        }
        json playerList = json::array();
        for (const std::string& name : players) {
            if (playerList.size() >= 64) break;
            playerList.push_back(name);
        }
        json modList = json::array();
        for (const std::string& name : mods) {
            if (modList.size() >= 500) break;
            modList.push_back(name);
        }
        Ask({{"t", "bot_ai"}, {"text", text.substr(0, 600)}, {"speaker", speaker.substr(0, 64)}, {"items", std::move(catalog)},
             {"players", std::move(playerList)}, {"mods", std::move(modList)}},
            [done = std::move(done)](const json& answer) {
                if (!Worked(answer)) {
                    done(false, Problem(answer), "");
                    return;
                }
                done(true, "", Text(Part(answer, "data"), "json"));
            });
    }

    void BotVoice(const std::string& text, Found done) {
        Ask({{"t", "bot_tts"}, {"text", text.substr(0, 500)}},
            [done = std::move(done)](const json& answer) {
                if (!Worked(answer)) {
                    done(false, Problem(answer), "");
                    return;
                }
                done(true, "", Text(Part(answer, "data"), "audio"));
            });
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

    std::optional<Show> CurrentShow() {
        std::scoped_lock guard(lock);
        return live;
    }

    void PlayShow(const std::string& name, float x, float y, float z, float yaw, Told done) {
        Ask({{"t", "show_play"}, {"show", name}, {"x", x}, {"y", y}, {"z", z}, {"yaw", yaw}},
            [done = std::move(done)](const json& answer) { done(Worked(answer), Worked(answer) ? "" : Problem(answer)); });
    }

    void PlayShow(const Show& show, Told done) {
        Ask({{"t", "show_play"}, {"show", show.name}, {"x", show.x}, {"y", show.y}, {"z", show.z}, {"yaw", show.yaw},
             {"everywhere", show.everywhere}, {"guard", show.guard}},
            [done = std::move(done)](const json& answer) { done(Worked(answer), Worked(answer) ? "" : Problem(answer)); });
    }

    void StopShow(Told done) {
        Ask({{"t", "show_stop"}},
            [done = std::move(done)](const json& answer) { done(Worked(answer), Worked(answer) ? "" : Problem(answer)); });
    }

    void SkipShow(Told done) {
        Ask({{"t", "show_skip"}, {"seconds", 10}},
            [done = std::move(done)](const json& answer) { done(Worked(answer), Worked(answer) ? "" : Problem(answer)); });
    }

    std::string EventText(const std::string& show, const std::string& file) {
        return Net::Get(kServer, "/ac/api/event/" + show + "/" + file);
    }

    void EventFile(const std::string& show, const std::string& file, const std::filesystem::path& target,
                   const Net::Expected& expected, const std::function<bool(std::size_t)>& progress) {
        Net::Download(kServer, "/ac/api/event/" + show + "/" + file, target, expected, progress);
    }
}
