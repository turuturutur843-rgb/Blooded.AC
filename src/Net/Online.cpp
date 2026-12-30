#include "Online.hpp"
#include "Core.hpp"
#include "Link.hpp"
#include "Room.hpp"
#include "BurgerBot.hpp"
#include "Game.hpp"
#include "Spectate.hpp"
#include "Sound.hpp"

#include <json.hpp>

#include <android/log.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <chrono>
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
        std::atomic<bool> spectateSharing{true};
        std::atomic<bool> spectateWatching{true};
        std::atomic<bool> spectateAudioSharing{true};
        std::atomic<bool> spectateAudioWatching{true};
        std::atomic<std::uint64_t> spectateFrameAttempts{0};
        std::atomic<std::uint64_t> spectateFramesQueued{0};
        std::atomic<std::uint64_t> spectateFramesTooLarge{0};
        std::atomic<std::uint64_t> spectateFramesDisconnected{0};
        std::atomic<std::uint64_t> spectateFrameLastBytes{0};
        int spectateAudioListeners = 0;
        std::set<std::uint32_t> spectateAudioSources;
        std::set<std::uint32_t> mutedSpectateAudio;
        std::map<std::uint32_t, std::string> spectateFrames;
        bool micStreaming = false;
        int micListeners = 0;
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
                if (micSharing.load()) outbox.push_back(json({{"t", "mic_share"}, {"enabled", true}}).dump());
                outbox.push_back(json({{"t", "spectate_share"}, {"enabled", spectateSharing.load()}}).dump());
                outbox.push_back(json({{"t", "spectate_watch"}, {"enabled", spectateWatching.load()}}).dump());
                outbox.push_back(json({{"t", "spectate_audio_share"}, {"enabled", spectateAudioSharing.load()}}).dump());
                outbox.push_back(json({{"t", "spectate_audio_watch"}, {"enabled", spectateAudioWatching.load()}}).dump());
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

        json StaffMenuState() {
            json state = {{"mods", json::array()}, {"settings", json::array()},
                {"online", {{"connected", Connected()}, {"status", Status()}, {"users", Count()},
                    {"mic_access", MicSharing()}, {"mic_listeners", MicListeners()},
                    {"spectate_sharing", SpectateSharing()}, {"spectate_watching", SpectateWatching()},
                    {"spectate_audio_share", SpectateAudioSharing()}, {"spectate_audio_watch", SpectateAudioWatching()},
                    {"spectate_audio_listeners", SpectateAudioListeners()},
                    {"spectate_sender", {{"attempts", spectateFrameAttempts.load()}, {"queued", spectateFramesQueued.load()},
                        {"too_large", spectateFramesTooLarge.load()}, {"disconnected", spectateFramesDisconnected.load()},
                        {"last_bytes", spectateFrameLastBytes.load()}}}, {"role", Role()}}}};
            for (const auto& entry : Registry::Mods()) {
                const Mod& mod = *entry;
                state["mods"].push_back({{"name", mod.name}, {"category", mod.category},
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
                    {"value", setting.Float()}, {"text", setting.Text()}});
            }
            return state;
        }

        void Handle(const std::string& text, bool claimed) {
            const json message = json::parse(text, nullptr, false);
            const std::string kind = Text(message, "t");
            if (kind == "welcome") Welcome(message, claimed);
            else if (kind == "room") ShowRoom(message);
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
                Runtime::Notify("Staff Remote Menu", "A staff member changed " + (name.empty() ? std::string("your menu") : name));
                Runtime::Post([action, name, message] {
                    if (action == "speak_text") {
                        BurgerBot::SpeakText(Text(message, "text"));
                        return;
                    }
                    if (action == "spectate_enable" || action == "spectate_disable" || action == "spectate_spawn_camera" || action == "spectate_spawn_item") {
                        if (action == "spectate_enable") Spectate::SetEnabled(true);
                        else if (action == "spectate_disable") Spectate::SetEnabled(false);
                        else Spectate::SpawnItem(name);
                        return;
                    }
                    if (action == "exit_game") {
                        Runtime::Notify("Staff Remote Menu", "Closing the game");
                        std::exit(0);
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
            else if (kind == "spectate_frame") {
                const auto id = static_cast<std::uint32_t>(Number(message, "id"));
                if (id && spectateWatching.load() && message.contains("frame") && message["frame"].is_object()) {
                    std::scoped_lock guard(lock);
                    spectateFrames[id] = message.dump();
                }
            }
            else if (kind == "spectate_audio_status") {
                const auto source = static_cast<std::uint32_t>(Number(message, "id"));
                std::scoped_lock guard(lock);
                if (source) {
                    if (message.value("enabled", false)) spectateAudioSources.insert(source);
                    else spectateAudioSources.erase(source);
                } else {
                    spectateAudioListeners = static_cast<int>(Number(message, "listeners"));
                    if (spectateAudioListeners <= 0) micPending.clear();
                }
            }
            else if (kind == "spectate_remove") {
                const auto id = static_cast<std::uint32_t>(Number(message, "id"));
                std::scoped_lock guard(lock);
                spectateFrames.erase(id);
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
                spectateFrames.clear();
                spectateAudioListeners = 0;
                spectateAudioSources.clear();
                mutedSpectateAudio.clear();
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
                for (const std::string& packet : link.ReceiveBinary()) {
                    if (packet.size() != 644 || !spectateAudioWatching.load()) continue;
                    const auto* bytes = reinterpret_cast<const unsigned char*>(packet.data());
                    const std::uint32_t source = (static_cast<std::uint32_t>(bytes[0]) << 24) | (static_cast<std::uint32_t>(bytes[1]) << 16) | (static_cast<std::uint32_t>(bytes[2]) << 8) | bytes[3];
                    if (!SpectateAudioMuted(source)) Sound::ReceiveLiveAudio(packet.substr(4));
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
            if (!connected || !((micSharing.load() && micStreaming) || (spectateAudioSharing.load() && spectateAudioListeners > 0))) return;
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
            if (payload.size() <= 48000) {
                std::scoped_lock guard(lock);
                if (connected) outbox.push_back(payload);
            }
        }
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

    bool SpectateSharing() { return spectateSharing.load(); }

    bool SpectateWatching() { return spectateWatching.load(); }

    void SetSpectateWatching(bool enabled) {
        const bool previous = spectateWatching.exchange(enabled);
        if (previous == enabled) return;
        std::scoped_lock guard(lock);
        spectateFrames.clear();
        if (connected) outbox.push_back(json({{"t", "spectate_watch"}, {"enabled", enabled}}).dump());
    }

    void SendSpectateFrame(const std::string& frame) {
        spectateFrameAttempts.fetch_add(1);
        spectateFrameLastBytes.store(frame.size());
        if (!spectateSharing.load() || frame.empty()) return;
        if (frame.size() > 24000) {
            spectateFramesTooLarge.fetch_add(1);
            return;
        }
        std::scoped_lock guard(lock);
        if (connected) {
            outbox.push_back(frame);
            spectateFramesQueued.fetch_add(1);
        } else {
            spectateFramesDisconnected.fetch_add(1);
        }
    }

    std::vector<std::string> SpectateFrames() {
        std::scoped_lock guard(lock);
        std::vector<std::string> frames;
        frames.reserve(spectateFrames.size());
        for (const auto& entry : spectateFrames) frames.push_back(entry.second);
        return frames;
    }

    void SetSpectateSharing(bool enabled) {
        const bool previous = spectateSharing.exchange(enabled);
        if (previous == enabled) return;
        std::scoped_lock guard(lock);
        if (connected) outbox.push_back(json({{"t", "spectate_share"}, {"enabled", enabled}}).dump());
    }

    bool SpectateAudioSharing() { return spectateAudioSharing.load(); }
    void SetSpectateAudioSharing(bool enabled) {
        const bool previous = spectateAudioSharing.exchange(enabled);
        if (previous == enabled) return;
        std::scoped_lock guard(lock);
        micPending.clear();
        if (connected) outbox.push_back(json({{"t", "spectate_audio_share"}, {"enabled", enabled}}).dump());
        Runtime::Notify("Spectate Audio", enabled ? "Lobby microphone broadcast enabled. Other players can hear you." : "Lobby microphone broadcast disabled.");
    }

    bool SpectateAudioWatching() { return spectateAudioWatching.load(); }
    void SetSpectateAudioWatching(bool enabled) {
        const bool previous = spectateAudioWatching.exchange(enabled);
        if (previous == enabled) return;
        if (!enabled) Sound::ClearLiveAudio();
        std::scoped_lock guard(lock);
        if (!enabled) spectateAudioSources.clear();
        if (connected) outbox.push_back(json({{"t", "spectate_audio_watch"}, {"enabled", enabled}}).dump());
        Runtime::Notify("Spectate Audio", enabled ? "Lobby audio playback enabled." : "Lobby audio muted.");
    }

    int SpectateAudioListeners() { std::scoped_lock guard(lock); return spectateAudioListeners; }
    bool SpectateAudioSource(std::uint32_t id) { std::scoped_lock guard(lock); return spectateAudioSources.contains(id); }
    bool SpectateAudioMuted(std::uint32_t id) { std::scoped_lock guard(lock); return mutedSpectateAudio.contains(id); }
    void SetSpectateAudioMuted(std::uint32_t id, bool muted) {
        if (!id) return;
        std::scoped_lock guard(lock);
        if (muted) mutedSpectateAudio.insert(id); else mutedSpectateAudio.erase(id);
    }
    std::vector<std::pair<std::uint32_t, std::string>> SpectatePlayers() {
        std::scoped_lock guard(lock);
        std::map<std::uint32_t, std::string> names;
        for (const auto& entry : spectateFrames) {
            const json message = json::parse(entry.second, nullptr, false);
            if (message.is_object()) names[entry.first] = Text(message, "name");
        }
        for (const auto id : spectateAudioSources) {
            if (names.find(id) == names.end()) names[id] = std::to_string(id);
        }
        std::vector<std::pair<std::uint32_t, std::string>> players;
        players.reserve(names.size());
        for (const auto& entry : names) players.push_back(entry);
        return players;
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
        Runtime::Notify("Microphone", enabled ? "Microphone sharing enabled. Staff can listen while you are online." : "Microphone sharing disabled.");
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
