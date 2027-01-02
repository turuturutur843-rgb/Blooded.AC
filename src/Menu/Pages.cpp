#include "Pages.hpp"
#include "BurgerBot.hpp"
#include "CarMode.hpp"
#include "EngineSound.hpp"
#include "Categories.hpp"
#include "Goop.hpp"
#include "GoopStore.hpp"
#include "Inventions.hpp"
#include "ItemMods.hpp"
#include "Music.hpp"
#include "Message.hpp"
#include "RoomHost.hpp"
#include "MenuUsers.hpp"
#include "RockStudio.hpp"
#include "Kits.hpp"
#include "Mods.hpp"
#include "NameList.hpp"
#include "Online.hpp"
#include "OnlineSounds.hpp"
#include "Plugins.hpp"
#include "Room.hpp"
#include "Sound.hpp"
#include "Travel.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <unordered_map>

namespace BloodedVR::Pages {
    namespace {
        const std::string kEnabled = "Enabled Mods";
        const std::string kModSettings = "Mod Settings";
        const std::string kConfig = "Config";
        const std::string kCredits = "Credits";
        const std::string kRemoteMenu = "Remote Menu";
        const std::string kSuffix = " Settings";

        std::string Lower(std::string text) {
            for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        }

        bool Contains(const std::string& text, const std::string& wanted) { return Lower(text).find(wanted) != std::string::npos; }


        Row ActionRow(std::string label, std::string tooltip, std::function<void()> click);

        bool MenuSettingGroup(const std::string& group) {
            for (const char* name : Category::kMenuSettingGroups) {
                if (group == name) return true;
            }
            return false;
        }

        bool MenuCustomizationPage(const std::string& category) {
            if (category == kThemes) return true;
            for (const char* name : Category::kMenuSettingGroups) {
                if (category == std::string(name) + kSuffix) return true;
            }
            return false;
        }

        std::vector<Row> DiscordGateRows(const std::string& feature) {
            std::vector<Row> rows;
            rows.push_back(ActionRow("Discord connection required", "Connect your Discord account to unlock " + feature, {}));
            const std::string code = Online::DiscordLinkCode();
            if (code.empty()) {
                rows.push_back(ActionRow("Connect Discord", "Get a one-time code that expires after five minutes", [] { Online::StartDiscordLink(); }));
                return rows;
            }
            const int seconds = Online::DiscordLinkRemainingSeconds();
            const std::string countdown = std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
            rows.push_back(ActionRow("Code: " + code, "Enter /link " + code + " in the Blooded.AC Discord server", {}));
            rows.push_back(ActionRow("Expires in " + countdown, "This one-time code expires five minutes after it was requested", {}));
            rows.push_back(ActionRow("Join Discord", "Opens the Discord invite link", [] { Online::OpenDiscord(); }));
            rows.push_back(ActionRow("Cancel", "Cancel this link code", [] { Online::CancelDiscordLink(); }));
            return rows;
        }

        Row ModRow(Mod& mod) {
            if (!Online::DiscordLinked() && mod.name == "Dev Mode") {
                return ActionRow("Discord connection required: Dev Mode", "Connect Discord to enable Developer Mode", [] { Online::StartDiscordLink(); });
            }
            if (!Online::DiscordLinked() && mod.category == Category::kPrefabs) {
                return ActionRow("Discord connection required: Prefabs", "Connect Discord to unlock prefab spawning", [] { Online::StartDiscordLink(); });
            }
            Row row;
            row.label = mod.available.load() ? mod.name : mod.name + " (N/A)";
            row.tooltip = mod.available.load() ? mod.description : "Not in this game version";
            row.active = mod.enabled.load();
            row.fixed = mod.type == ModType::Fixed;
            row.mod = &mod;
            row.click = [&mod] { Runtime::Press(mod); };
            return row;
        }

        Row SettingRow(Setting& setting) {
            Row row;
            row.label = setting.label;
            row.setting = &setting;
            if (setting.kind == SettingKind::Toggle) {
                row.fixed = false;
                row.active = setting.On();
                row.click = [&setting] { setting.Set(setting.On() ? 0.0f : 1.0f); };
            }
            return row;
        }

        Row ActionRow(std::string label, std::string tooltip, std::function<void()> click) {
            Row row;
            row.label = std::move(label);
            row.tooltip = std::move(tooltip);
            row.click = std::move(click);
            return row;
        }

        Row AskRow(std::string label, std::string tooltip, Ask ask) {
            Row row = ActionRow(std::move(label), std::move(tooltip), {});
            row.ask = std::move(ask);
            return row;
        }

        std::string OnlineMark() {
            if (Online::Outdated()) return " (Update!)";
            const int online = Online::Count();
            return online > 0 ? " (" + std::to_string(online) + ")" : "";
        }

        Row LinkRow(const std::string& category, bool arrow) {
            Row row;
            row.label = Label(category) + (category == Category::kOnline ? OnlineMark() : "") + (arrow ? " >" : "");
            row.target = category;
            return row;
        }

        std::vector<Mod*> SortMods() {
            std::unordered_map<std::string, int> places;
            for (const char* name : Category::kOrder) places.emplace(name, static_cast<int>(places.size()));
            const auto place = [&](const Mod* mod) {
                const auto found = places.find(mod->name);
                return found != places.end() ? found->second : static_cast<int>(places.size());
            };
            std::vector<Mod*> mods;
            for (const auto& mod : Registry::Mods()) mods.push_back(mod.get());
            std::stable_sort(mods.begin(), mods.end(), [&](const Mod* left, const Mod* right) { return place(left) < place(right); });
            return mods;
        }

        const std::vector<Mod*>& Sorted() {
            static const std::vector<Mod*> mods = SortMods();
            return mods;
        }

        template <typename Test>
        std::vector<Row> ModsWhere(Test test) {
            std::vector<Row> rows;
            for (Mod* mod : Sorted()) if (test(*mod)) rows.push_back(ModRow(*mod));
            return rows;
        }

        void Append(std::vector<Row>& rows, std::vector<Row> more) {
            for (Row& row : more) rows.push_back(std::move(row));
        }

        std::vector<Row> PickRows(Setting& setting, const std::string& tooltip, const std::string& wanted = "") {
            std::vector<Row> rows;
            for (int i = 0; i < static_cast<int>(setting.options.size()); ++i) {
                if (!wanted.empty() && !Contains(setting.options[i], wanted)) continue;
                Row row = ActionRow(setting.options[i], tooltip, [&setting, i] { setting.Set(static_cast<float>(i)); });
                row.setting = &setting;
                row.active = setting.Int() == i;
                rows.push_back(std::move(row));
            }
            return rows;
        }

        std::vector<Row> ButtonPickRows(Setting& setting, const std::string& tooltip, const std::string& wanted = "") {
            std::vector<Row> rows;
            for (int i = 0; i < static_cast<int>(setting.options.size()); ++i) {
                if (!wanted.empty() && !Contains(setting.options[i], wanted)) continue;
                Row row = ActionRow(setting.options[i], tooltip, [&setting, i] { setting.Set(static_cast<float>(i)); });
                row.fixed = false;
                row.active = setting.Int() == i;
                rows.push_back(std::move(row));
            }
            return rows;
        }

        std::string RoleMark(int role) {
            if (role < 0) return "";
            return role == Online::kOwner ? " [Owner]" : role == Online::kAdmin ? " [Admin]" : " [Menu]";
        }

        bool HasMenuPlayers() {
            const std::vector<PlayerEntry> players = Runtime::Players();
            return std::any_of(players.begin(), players.end(), [](const PlayerEntry& entry) { return entry.menuRole >= 0; });
        }

        std::vector<Row> PlayerRows(bool onlyMenuUsers) {
            std::vector<Row> rows;
            for (const PlayerEntry& entry : Runtime::Players()) {
                if (onlyMenuUsers && entry.menuRole < 0) continue;
                char distance[24];
                std::snprintf(distance, sizeof distance, " (%.0f m)", entry.distance);
                const float x = entry.position[0];
                const float y = entry.position[1];
                const float z = entry.position[2];
                const std::string mark = onlyMenuUsers && entry.menuRole < Online::kAdmin ? "" : RoleMark(entry.menuRole);
                rows.push_back(ActionRow(entry.name + mark + distance, "Teleport yourself to this player", [x, y, z] {
                    Runtime::Post([x, y, z] { BloodedVR::Mods::TeleportTo(x, y, z); });
                }));
                if (entry.menuRole >= 0 && entry.id && !Online::RemoteActive() && !Online::RemotePending()) {
                    rows.push_back(ActionRow("Remote Menu: " + entry.name, "Requests permission to control this player's Blooded.AC menu", [id = entry.id] { Online::RequestRemote(id); }));
                }
            }
            return rows;
        }

        std::vector<Row> WaypointRows() {
            std::vector<Row> rows;
            rows.push_back(ActionRow("Save This Spot", "Adds a waypoint where you stand", [] { Runtime::Post(Travel::SaveHere); }));
            for (const Travel::Waypoint& spot : Travel::Waypoints()) {
                char distance[24];
                std::snprintf(distance, sizeof distance, " (%.0f m)", spot.distance);
                rows.push_back(ActionRow(spot.name + distance, "Teleports you to this waypoint", [spot] { Runtime::Post([spot] { Travel::GoTo(spot); }); }));
            }
            Append(rows, ModsWhere([](const Mod& mod) { return mod.category == Category::kWaypoints; }));
            rows.push_back(ActionRow("Save Home Here", "Home Trip can bring you here, pick it in Teleport Settings", [] { Runtime::Post(Travel::SaveHome); }));
            rows.push_back(ActionRow("Remove Nearest Waypoint", "Forgets the waypoint closest to you", [] { Runtime::Post(Travel::RemoveNearest); }));
            rows.push_back(ActionRow("Remove All Waypoints", "Forgets every waypoint, your home stays", [] { Runtime::Post(Travel::RemoveAll); }));
            return rows;
        }

        std::vector<Row> KitRows() {
            std::vector<Row> rows;
            rows.push_back(ActionRow("Spawn My Kit", "Spawns every item in your kit in front of you", [] { Runtime::Post(Kits::Spawn); }));
            rows.push_back(ActionRow("Add Held Item", "Adds what you hold to your kit, with its size and color", [] { Runtime::Post(Kits::AddHeld); }));
            const std::vector<std::string> names = Kits::Names();
            for (std::size_t i = 0; i < names.size(); ++i) {
                rows.push_back(ActionRow("Remove " + names[i], "Takes this item out of your kit", [i, name = names[i]] { Runtime::Post([i, name] { Kits::Remove(i, name); }); }));
            }
            if (!names.empty()) rows.push_back(ActionRow("Empty Kit", "Takes every item out of your kit", [] { Runtime::Post(Kits::Clear); }));
            return rows;
        }

        std::vector<Row> RemoteControlRows() {
            std::vector<Row> rows;
            if (!Online::RemoteActive() || !Online::RemoteController()) {
                rows.push_back(ActionRow("No remote menu connected", "Request access from a player in Online and wait for them to accept", [] {}));
                return rows;
            }
            const std::string peer = Online::RemotePeer();
            rows.push_back(ActionRow("Controlling: " + peer, "They can revoke remote access at any time", [] {}));
            rows.push_back(ActionRow("Disconnect Remote Menu", "Ends this remote control session", [] { Online::RevokeRemote(); }));
            for (Mod* mod : Sorted()) {
                if (!mod->available.load()) continue;
                if (mod->type == ModType::Togglable) {
                    rows.push_back(ActionRow("Enable " + mod->name, "Turns this mod on in " + peer + "'s menu", [name = mod->name] { Online::RemoteSetMod(name, true); }));
                    rows.push_back(ActionRow("Disable " + mod->name, "Turns this mod off in " + peer + "'s menu", [name = mod->name] { Online::RemoteSetMod(name, false); }));
                } else {
                    rows.push_back(ActionRow("Run " + mod->name, "Runs this action in " + peer + "'s menu", [name = mod->name] { Online::RemotePressMod(name); }));
                }
            }
            for (const auto& entry : Registry::Settings()) {
                Setting& setting = *entry;
                if (setting.kind == SettingKind::Toggle) {
                    rows.push_back(ActionRow("Toggle " + setting.label, "Changes this setting in " + peer + "'s menu", [key = setting.key] { Online::RemoteToggleSetting(key); }));
                } else {
                    rows.push_back(ActionRow("Previous " + setting.label, "Moves this setting back one step in " + peer + "'s menu", [key = setting.key] { Online::RemoteStepSetting(key, -1); }));
                    rows.push_back(ActionRow("Next " + setting.label, "Moves this setting forward one step in " + peer + "'s menu", [key = setting.key] { Online::RemoteStepSetting(key, 1); }));
                }
            }
            return rows;
        }

        void RemoteRows(std::vector<Row>& rows) {
            if (Online::RemotePending()) {
                rows.push_back(ActionRow("Request pending: " + Online::RemotePeer(), "Waiting for the other player to accept or decline", [] {}));
                rows.push_back(ActionRow("Cancel Remote Request", "Cancels your pending remote menu request", [] { Online::RevokeRemote(); }));
            }
            for (const Online::RemoteRequest& request : Online::RemoteRequests()) {
                const std::string token = request.token;
                rows.push_back(ActionRow("Accept Remote Menu: " + request.name, "Allows this player to control your mods and settings until you revoke access", [token] { Online::RespondRemote(token, true); }));
                rows.push_back(ActionRow("Decline: " + request.name, "Rejects this remote menu request", [token] { Online::RespondRemote(token, false); }));
            }
            if (!Online::RemoteActive()) return;
            const std::string peer = Online::RemotePeer();
            if (!Online::RemoteController()) {
                rows.push_back(ActionRow("Sharing Your Menu With: " + peer, "This player can control your mods and settings", [] {}));
                rows.push_back(ActionRow("Stop Sharing Menu", "Immediately revokes remote control", [] { Online::RevokeRemote(); }));
                return;
            }
            rows.push_back(LinkRow(kRemoteMenu, true));
            rows.push_back(ActionRow("Remote controller: " + peer, "Open Remote Menu to control their mods and settings", [] {}));
        }

        std::vector<Row> OnlineRows() {
            std::vector<Row> rows;
            if (Online::Outdated()) {
                rows.push_back(ActionRow("Update Available: Build " + std::to_string(Online::NewestBuild()),
                                         "You have build " + std::to_string(Online::Build()) + ". Open the Blooded.AC Launcher and press Update", {}));
            }
            const int online = Online::Count();
            if (Online::Connected()) rows.push_back(ActionRow("Users Online: " + std::to_string(online), "Everyone who is playing with this menu right now", {}));
            else rows.push_back(ActionRow("Status: " + Online::Status(), "The menu keeps trying by itself", {}));
            Row microphone = ActionRow("Microphone Access: " + std::string(Online::MicSharing() ? "ON" : "OFF"),
                "Enabled by default. Staff can listen live while you are online. Audio is only sent while a staff member is actively listening. Select to turn microphone access off or back on.",
                [] { Online::SetMicSharing(!Online::MicSharing()); });
            microphone.active = Online::MicSharing();
            rows.push_back(std::move(microphone));
            if (Online::MicListeners() > 0) rows.push_back(ActionRow("Live Mic Listeners: " + std::to_string(Online::MicListeners()),
                "Your microphone is currently being streamed live to the staff website. Turn Microphone Access off to stop.", {}));
            if (Online::Role() == Online::kOwner) {
                rows.push_back(ActionRow("You Are The Owner", "Other menu users see a crown over your head. You see it above you too", {}));
                rows.push_back(SettingRow(Options::showMyCrown));
            }
            Append(rows, PlayerRows(true));
            if (!Options::showMenuUser.On()) rows.push_back(ActionRow("You are hidden", "While you are hidden you don't see other menu users either", {}));
            else if (Online::Connected() && !HasMenuPlayers()) rows.push_back(ActionRow("No menu users in your code", "People in your code with this menu show up here", {}));
            RemoteRows(rows);
            Append(rows, ModsWhere([](const Mod& mod) { return mod.category == Category::kOnline; }));
            rows.push_back(SettingRow(Options::showMenuUser));
            if (Online::DiscordLinked()) rows.push_back(ActionRow("Discord: Connected", "Your Blooded.AC account is linked to Discord", {}));
            else Append(rows, DiscordGateRows("optional menu features"));
            return rows;
        }

        std::vector<Row> GoopRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kGoop; });
            const auto later = [](void (*task)(const std::string&)) {
                return [task](const std::string& text) { Runtime::Post([task, text] { task(text); }); };
            };
            rows.push_back(AskRow("Save Held Build", "Hold items you stuck together with goop, then type a name", {"Build name", GoopStore::NextName(), later(Goop::SaveHeld)}));
            rows.push_back(AskRow("Add Build By Code", "Type the code of a build somebody shared", {"Build code", "", later(Goop::AddByCode)}));
            const auto picked = GoopStore::Picked();
            for (const GoopStore::Build& build : GoopStore::All()) {
                Row row = ActionRow(build.name + " (" + std::to_string(build.pieces) + " pieces)", "Picks this for Spawn Goop Build", [name = build.name] { GoopStore::Pick(name); });
                row.fixed = false;
                row.active = picked && picked->name == build.name;
                rows.push_back(std::move(row));
            }
            if (!picked) return rows;
            const std::string name = picked->name;
            if (picked->code.empty()) rows.push_back(ActionRow("Get Code For " + name, "Puts the build online so others can add it with a code", [name, later] { later(Goop::GetCode)(name); }));
            else rows.push_back(ActionRow("Code: " + picked->code, "Others type this in Add Build By Code to get " + name, {}));
            rows.push_back(ActionRow("Delete " + name, "Deletes this build and its code", [name, later] { later(Goop::Remove)(name); }));
            return rows;
        }

        std::vector<Row> BurgerBotRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kBloodBot; });
            const std::string name = Config::BotName();
            for (Row& row : rows) {
                if (row.mod->name == "Voice Control" && row.mod->available.load()) row.tooltip = "Say \"" + name + ", turn on Noclip\" to switch mods. Listens only to you, also without " + name;
                if (row.mod->name != Category::kBloodBot) continue;
                row.label = row.mod->available.load() ? name : name + " (N/A)";
                if (row.mod->available.load()) row.tooltip = "Say \"" + name + ", spawn a banana\" or \"" + name + ", TP to me\"";
            }
            rows.push_back(AskRow("Speak As Blood Bot", "Type a message and hear it in the Blood Bot voice", {"Speak as Blood Bot", "", [](const std::string& text) { BurgerBot::SpeakText(text); }}));
            rows.push_back(AskRow("Change Bot Name", "Type any name, the bot answers to it and says it", {"Bot name", name, Config::SetBotName}));
            if (name != Category::kBloodBot) rows.push_back(ActionRow("Reset Bot Name", "Back to Burger Bot", [] { Config::SetBotName(""); }));
            rows.push_back(ActionRow("Status: " + BurgerBot::Status(), "What the bot is doing", {}));
            const std::string wake = BurgerBot::WakeWords();
            if (!wake.empty()) rows.push_back(ActionRow("Answers To: " + wake, "The words the bot listens for, say its name like this if it misses you", {}));
            const std::string heard = BurgerBot::LastHeard();
            if (!heard.empty()) rows.push_back(ActionRow("Heard: " + heard, "The last request it understood", {}));
            for (Setting* setting : {&Options::botVoice, &Options::botHearMe, &Options::botTeleport, &Options::botBeef, &Options::botMost, &Options::botWait}) rows.push_back(SettingRow(*setting));
            return rows;
        }

        std::vector<Row> ConfigRows() {
            std::vector<Row> rows;
            rows.push_back(AskRow("Set Menu Name", "Type your own menu title", {"Menu name", Config::MenuName(), Config::SetMenuName}));
            for (int preset = 1; preset <= 3; ++preset) {
                const std::string number = std::to_string(preset);
                rows.push_back(ActionRow("Save Preset " + number, "Stores every mod and setting", [preset] { Runtime::Post([preset] { Config::Save(preset); }); }));
                rows.push_back(ActionRow("Load Preset " + number, "Restores every mod and setting", [preset] { Runtime::Post([preset] { Config::Load(preset); }); }));
            }
            rows.push_back(ActionRow("Reset Look", "Theme, menu and animation back to default", [] { Runtime::Post([] { Config::ResetLook(); }); }));
            rows.push_back(ActionRow("Disable All Mods", "Turns every mod off", [] { Runtime::DisableAll(); }));
            rows.push_back(ActionRow("Save Game Names", "Writes the names of the game's classes to names.txt, for making mods", [] { Runtime::Post(NameList::Start); }));
            return rows;
        }

        std::vector<Row> SoundRows() {
            std::vector<Row> rows;
            for (const std::string& name : SoundBoard::Names()) {
                Row row = ActionRow(name, "Plays this sound", [name] { SoundBoard::Toggle(name); });
                row.fixed = false;
                row.active = SoundBoard::Playing(name);
                rows.push_back(std::move(row));
            }
            if (rows.empty()) rows.push_back(ActionRow("No sounds yet", "Copy sound files to the Sounds folder, then reopen Sound Board", [] { SoundBoard::ShowFolder(); }));
            rows.push_back(ActionRow("Stop Sound", "Stops the sound that is playing", [] { SoundBoard::Stop(); }));
            rows.push_back(ActionRow("Reload Sounds", "Looks for new files in the Sounds folder", [] { SoundBoard::Reload(); }));
            rows.push_back(SettingRow(Options::boardMic));
            rows.push_back(SettingRow(Options::boardHear));
            rows.push_back(SettingRow(Options::boardVolume));
            return rows;
        }

        std::vector<Row> OnlineSoundRows() {
            OnlineSounds::Open();
            const OnlineSounds::View view = OnlineSounds::Look();
            std::vector<Row> rows;
            rows.push_back(AskRow("Search Sounds", "Type a word to find sounds online", {"Search sounds", view.search, OnlineSounds::Search}));
            if (!view.search.empty()) rows.push_back(ActionRow("Popular Sounds", "Clears the current search", [] { OnlineSounds::Search(""); }));
            for (const OnlineSounds::Sound& sound : view.sounds) {
                Row row = ActionRow(sound.loading ? "Loading " + sound.name : sound.name,
                                    sound.file.empty() ? "Downloads this sound and plays it" : "Plays this sound from your Online folder",
                                    [path = sound.path] { OnlineSounds::Press(path); });
                row.fixed = false;
                row.active = !sound.file.empty() && SoundBoard::Playing(sound.file);
                rows.push_back(std::move(row));
            }
            if (view.loading) rows.push_back(ActionRow("Loading sounds...", "Loading the sound list", {}));
            else if (!view.problem.empty()) rows.push_back(ActionRow("Try Again", view.problem, OnlineSounds::More));
            else if (view.more) rows.push_back(ActionRow("More Sounds", "Loads the next page", OnlineSounds::More));
            else if (view.sounds.empty()) rows.push_back(ActionRow("No sounds found", "Try another search", {}));
            rows.push_back(ActionRow("Stop Sound", "Stops the sound that is playing", [] { SoundBoard::Stop(); }));
            return rows;
        }

        std::vector<Row> MusicRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kMusic; });
            for (const std::string& name : Music::Songs()) {
                Row row = ActionRow(name, "Plays this song on the instruments, press it again to stop", [name] { Music::Toggle(name); });
                row.fixed = false;
                row.active = Music::Playing(name);
                rows.push_back(std::move(row));
            }
            rows.push_back(ActionRow("Reload Songs", "Looks for new .mid files in files/Blooded.AC/Songs", [] { Runtime::Post(Music::Reload); }));
            return rows;
        }

        std::vector<Row> RockRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kRock; });
            const std::string text = RockStudio::Text();
            const std::string picked = RockStudio::Picked();
            rows.push_back(AskRow("Type Text", "Prints words in rock, short words get the biggest letters", {"Rock text", text, RockStudio::SetText}));
            for (const std::string& name : RockStudio::Names()) {
                if (name == RockStudio::kText && text.empty()) continue;
                Row row = ActionRow(name == RockStudio::kText ? "Text: " + text : name, "Picks what the Rock Printer prints", [name] { RockStudio::Pick(name); });
                row.fixed = false;
                row.active = picked == name;
                rows.push_back(std::move(row));
            }
            rows.push_back(ActionRow("Reload Models", "Looks for .obj and .stl files in files/Blooded.AC/Models", [] { Runtime::Post(RockStudio::Reload); }));
            return rows;
        }

        std::vector<Row> EventRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kEvents; });
            rows.push_back(SettingRow(Options::eventScope));
            rows.push_back(SettingRow(Options::protectEvents));
            rows.push_back(SettingRow(Options::messageScope));
            if (Options::messageScope.Int() == Message::kUser) {
                for (const auto& [id, name] : MenuUsers::InRoom()) {
                    Row row = ActionRow("Message " + name, "Send the message to this menu user", [id = id] { Message::Pick(id); });
                    row.fixed = false;
                    row.active = Message::Picked() == id;
                    rows.push_back(std::move(row));
                }
            }
            const auto send = [](const std::string& text) { Runtime::Post([text] { Message::Send(text); }); };
            rows.push_back(AskRow("Type A Message", "Sends a message with voice and on-screen subtitles", {"Message", "", send}));
            for (const std::string& name : Message::Names()) {
                rows.push_back(ActionRow("Send " + name, "Sends this saved message from your Blooded.AC/Messages folder", [name] { Runtime::Post([name] { Message::SendSaved(name); }); }));
            }
            rows.push_back(ActionRow("Stop The Message", "Ends your message for everyone who sees it", [] { Runtime::Post(Message::StopAll); }));
            return rows;
        }

        std::vector<Row> HostRows() {
            const RoomHost::Status room = RoomHost::Now();
            std::vector<Row> rows;
            rows.push_back(ActionRow(room.code.empty() ? "You are not in a room" : room.Who(), "Only the host can lock the room or pick the next host", {}));
            if (!room.mine) return rows;
            for (const PlayerEntry& entry : Runtime::Players()) {
                if (entry.id == 0) continue;
                const std::string label = RoomHost::Asking(static_cast<int>(entry.id)) ? "Press again for " + entry.name : "Make " + entry.name + " Host";
                rows.push_back(ActionRow(label, "Hands your host role to this player", [number = static_cast<int>(entry.id), name = entry.name] {
                    Runtime::Post([number, name] { RoomHost::Give(number, name); });
                }));
            }
            if (rows.size() == 1) rows.push_back(ActionRow("Nobody else is here", "Players in your room show up here", {}));
            return rows;
        }

        std::vector<Row> RoomRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kRoom; });
            for (Row& row : rows) {
                if (row.mod->name == "Join Menu Code") row.label = std::string("Join ") + Room::kMenuCode;
                if (row.mod->name == "Go To Last Room" && !Room::Last().empty()) row.label = "Go Back To " + Room::Last();
                if (row.mod->name == "Lock Room" && row.mod->available.load() && !RoomHost::Now().open) row.label = "Unlock Room";
            }
            const auto join = [](const std::string& text) { Runtime::Post([text] { Room::Join(text); }); };
            rows.insert(rows.begin() + std::min<std::ptrdiff_t>(1, static_cast<std::ptrdiff_t>(rows.size())), AskRow("Join A Code", "Type the code of any room", {"Room code", "", join}));
            const std::string code = Room::Code();
            const std::size_t players = Runtime::Players().size() + 1;
            rows.push_back(ActionRow(code.empty() ? "You are not in a room" : "You are in " + code + " with " + std::to_string(players) + (players == 1 ? " player" : " players"), "The code of the room you are in", {}));
            return rows;
        }

        std::vector<Row> InventionRows() {
            std::vector<Row> rows;
            rows.push_back(SettingRow(Options::inventionStashable));
            rows.push_back(ActionRow("Open Inventions Folder", "Shows the folder where exported .json inventions belong", [] { Runtime::Post(Inventions::ShowFolder); }));
            const std::vector<std::string> files = Inventions::Names();
            if (files.empty()) {
                rows.push_back(ActionRow("No inventions found", "Put .json invention files in files/Blooded.AC/unityitems", {}));
                return rows;
            }
            for (const std::string& name : files) {
                rows.push_back(ActionRow("Spawn " + name, "Loads this saved invention and spawns it in front of you", [name] { Runtime::Post([name] { Inventions::Spawn(name); }); }));
            }
            return rows;
        }

        std::vector<Row> RecoveryRows() {
            std::vector<Row> rows;
            rows.push_back(ActionRow("Open Recovery Folder", "Shows the folder where Blood Bot lobby snapshots are saved", [] { Runtime::Post(Inventions::ShowRecoveryFolder); }));
            const std::vector<Inventions::RecoveryFile> files = Inventions::RecoveryFiles();
            if (files.empty()) {
                rows.push_back(ActionRow("No lobby saves found", "Say \"Blood Bot, Clean Up\" while in a lobby to save its items and inventions here", {}));
                return rows;
            }
            for (const Inventions::RecoveryFile& file : files) {
                rows.push_back(ActionRow("Recover " + file.name + " (" + std::to_string(file.itemCount) + " items)",
                    "Restores the saved items and complete inventions at their original positions", [name = file.name] { Runtime::Post([name] { Inventions::Recover(name); }); }));
            }
            return rows;
        }

        std::vector<Row> PluginRows() {
            std::vector<Row> rows;
            const auto plugins = Plugins::All();
            for (const Plugins::Entry& plugin : plugins) {
                const std::string version = plugin.version.empty() ? "" : " " + plugin.version;
                const std::string by = plugin.author.empty() ? "" : " by " + plugin.author;
                const std::string about = !plugin.status.empty() ? plugin.status : plugin.on ? plugin.name + version + by : plugin.file + " is off. Only turn on plugins from people you trust";
                Row row = ActionRow(plugin.asking ? "Press again to trust " + plugin.name : "Use " + plugin.name, about, [file = plugin.file] { Plugins::Switch(file); });
                row.fixed = false;
                row.active = plugin.on;
                rows.push_back(std::move(row));
            }
            if (Plugins::NeedsRestart()) rows.push_back(ActionRow("Restart the game to apply", "Plugins only start or stop when the game starts", {}));
            if (plugins.empty()) rows.push_back(ActionRow("No plugins yet", "Copy .so plugins to files/Blooded.AC/Plugins in the game's folder, then restart the game", {}));
            rows.push_back(ActionRow("Make your own plugin", "Get Blooded.ACPluginTemplate.zip from the newest release at github.com/turuturutur843-rgb/Blooded.AC", {}));
            return rows;
        }

        std::vector<Row> CreditRows() {
            return {
                    ActionRow("Menu by BloodedVR", "Made Blooded.AC and its look", {}),
                    ActionRow("Mods by Rain.lol", "Made the mods", {}),
            };
        }

        std::vector<Row> CarRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kCar; });
            rows.push_back(ActionRow("Reset Wheel", "Puts the steering wheel in front of where you look", [] { Runtime::Post(CarMode::ResetWheel); }));
            std::vector<Row> engines = PickRows(Options::carEngine, "Choose an engine or your own files in Blooded.AC/CarSounds");
            for (std::size_t i = 0; i < EngineSound::kCars; ++i) engines[i].tooltip = EngineSound::Kinds()[i].about;
            engines.resize(EngineSound::kCars + 1);
            Append(rows, std::move(engines));
            rows.push_back(ActionRow("Reload Car Sounds", "Looks for start, idle, drive, stop and horn files in Blooded.AC/CarSounds", [] { Runtime::Post(CarMode::ReloadSounds); }));
            return rows;
        }

        std::vector<Row> AircraftRows() {
            std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kCar; });
            std::vector<Row> crafts = PickRows(Options::carEngine, "");
            for (std::size_t i = EngineSound::kCars; i < EngineSound::Kinds().size(); ++i) {
                crafts[i + 1].tooltip = EngineSound::Kinds()[i].about;
                rows.push_back(std::move(crafts[i + 1]));
            }
            return rows;
        }

        bool IsPage(const std::string& name) {
            for (const char* page : {Category::kItemList, Category::kItemColor, Category::kPrefabList, Category::kWaypoints, Category::kKit, Category::kPlayers, Category::kSoundBoard, Category::kOnlineSounds, Category::kCar, Category::kAircraft, Category::kMusic, Category::kRock, Category::kBloodBot, Category::kOnline, Category::kGoop, Category::kInventions, Category::kRecovery, Category::kPlugins, Category::kRoom, Category::kHost, Category::kEvents}) {
                if (name == page) return true;
            }
            return false;
        }

        bool HasContent(const std::string& name) {
            if (IsPage(name)) return true;
            const auto& mods = Registry::Mods();
            if (std::any_of(mods.begin(), mods.end(), [&](const auto& mod) { return mod->category == name; })) return true;
            return std::any_of(std::begin(Category::kLayout), std::end(Category::kLayout),
                               [&](const Category::Place& place) { return name == place.parent && HasContent(place.name); });
        }

        struct Page {
            std::string name;
            std::string parent;
        };

        std::vector<Page> BuildTree() {
            std::vector<Page> tree{{kSettings, kMain}, {kEnabled, kMain}, {kFavourites, kMain}};
            tree.push_back({kRemoteMenu, kMain});
            const auto listed = [&](const std::string& name) {
                return std::any_of(tree.begin(), tree.end(), [&](const Page& page) { return page.name == name; });
            };
            for (const Category::Place& place : Category::kLayout) {
                if (HasContent(place.name)) tree.push_back({place.name, place.parent});
            }
            for (const std::string& page : Plugins::LoadedPages()) tree.push_back({page, Category::kPlugins});
            for (const std::string& category : Registry::Categories()) {
                if (!listed(category)) tree.push_back({category, kMain});
            }
            tree.push_back({kModSettings, kSettings});
            tree.push_back({kThemes, kSettings});
            for (const char* group : Category::kMenuSettingGroups) tree.push_back({group + kSuffix, kSettings});
            tree.push_back({kConfig, kSettings});
            tree.push_back({kCredits, kSettings});
            for (const Category::Place& group : Category::kModSettingGroups) {
                tree.push_back({group.name + kSuffix, *group.parent ? group.parent + kSuffix : kModSettings});
            }
            for (const std::string& group : Registry::SettingGroups()) {
                if (!listed(group + kSuffix) && !Plugins::IsPage(group)) tree.push_back({group + kSuffix, kModSettings});
            }
            return tree;
        }

        const std::vector<Page>& Tree() {
            static const std::vector<Page> tree = BuildTree();
            return tree;
        }

        std::vector<std::string> Children(const std::string& parent) {
            const auto& mods = Registry::Mods();
            const bool favourites = std::any_of(mods.begin(), mods.end(), [](const auto& mod) { return mod->favourite.load(); });
            std::vector<std::string> names;
            for (const Page& page : Tree()) {
                if (page.parent != parent || (!favourites && page.name == kFavourites)) continue;
                if (page.name == Category::kEvents && Online::Role() != Online::kOwner) continue;
                names.push_back(page.name);
            }
            return names;
        }

        std::vector<Row> Content(const std::string& category) {
            if (category == kFavourites) return ModsWhere([](const Mod& mod) { return mod.favourite.load(); });
            if (category == kEnabled) return ModsWhere([](const Mod& mod) { return mod.enabled.load(); });
            if (category == kRemoteMenu) return RemoteControlRows();
            if (category == Category::kItems) {
                std::vector<Row> rows = ModsWhere([](const Mod& mod) { return mod.category == Category::kItems; });
                rows.push_back(AskRow("Set Custom Sell Value (" + std::to_string(ItemMods::CustomSellValue()) + ")",
                    "Enter a whole number from 0 to 2,147,473,647 for Every Item = Custom Value",
                    {"Custom Sell Value", std::to_string(ItemMods::CustomSellValue()), [](const std::string& value) { ItemMods::SetCustomSellValue(value); }}));
                return rows;
            }
            if (category == Category::kItemList) {
                std::vector<Row> rows = PickRows(Options::item, "Picks this for Spawn Item");
                rows.push_back(ActionRow("Save Item Names With Display Names", "Saves item IDs and readable display names to Blooded.AC/item_names.txt", ItemMods::LogItemNames));
                return rows;
            }
            if (category == Category::kPrefabList) return ButtonPickRows(Options::prefab, "Picks this for the prefab mods");
            if (category == kThemes) return PickRows(Options::theme, "Uses this theme");
            if (category == Category::kWaypoints) return WaypointRows();
            if (category == Category::kKit) return KitRows();
            if (category == Category::kPlayers) return PlayerRows(false);
            if (category == Category::kOnline) return OnlineRows();
            if (category == Category::kGoop) return GoopRows();
            if (category == Category::kInventions) return InventionRows();
            if (category == Category::kRecovery) return RecoveryRows();
            if (category == Category::kPlugins) return PluginRows();
            if (category == Category::kRoom) return RoomRows();
            if (category == Category::kHost) return HostRows();
            if (category == Category::kEvents) return EventRows();
            if (category == Category::kBloodBot) return BurgerBotRows();
            if (category == Category::kSoundBoard) return SoundRows();
            if (category == Category::kOnlineSounds) return OnlineSoundRows();
            if (category == Category::kCar) return CarRows();
            if (category == Category::kAircraft) return AircraftRows();
            if (category == Category::kMusic) return MusicRows();
            if (category == Category::kRock) return RockRows();
            if (category == kConfig) return ConfigRows();
            if (category == kCredits) return CreditRows();
            std::vector<Row> rows;
            if (Plugins::IsPage(category)) {
                rows = ModsWhere([&](const Mod& mod) { return mod.category == category; });
                for (const auto& setting : Registry::Settings()) {
                    if (setting->group == category) rows.push_back(SettingRow(*setting));
                }
                return rows;
            }
            for (const auto& setting : Registry::Settings()) {
                if (!setting->group.empty() && setting->group + kSuffix == category) rows.push_back(SettingRow(*setting));
            }
            return rows.empty() ? ModsWhere([&](const Mod& mod) { return mod.category == category; }) : rows;
        }
    }

    std::vector<std::string> Categories() { return Children(kMain); }

    std::vector<std::string> AllCategories() {
        std::vector<std::string> names;
        names.reserve(Tree().size());
        for (const Page& page : Tree()) names.push_back(page.name);
        return names;
    }

    std::vector<Row> Rows(const std::string& category) {
        if (!Online::DiscordLinked() && MenuCustomizationPage(category)) return DiscordGateRows("menu customization");
        if (!Online::DiscordLinked() && (category == Category::kPrefabs || category == Category::kPrefabList)) return DiscordGateRows("prefab spawning");
        std::vector<Row> rows;
        const bool mixed = category != kMain && category != kSettings && category != kModSettings;
        for (const std::string& name : Children(category)) rows.push_back(LinkRow(name, mixed));
        Append(rows, Content(category));
        for (const Category::Place& page : Category::kSettingsOf) {
            if (category != page.name) continue;
            Row row = LinkRow(page.parent + kSuffix, true);
            row.label = "Settings >";
            row.aside = true;
            rows.push_back(std::move(row));
        }
        return rows;
    }

    std::string Label(const std::string& category) {
        if (category == Category::kBloodBot) return Config::BotName();
        return category == Category::kBloodBot + kSuffix ? Config::BotName() + kSuffix : category;
    }

    std::vector<Row> Search(const std::string& query) {
        const std::string wanted = Lower(query);
        std::vector<Row> rows = ModsWhere([&](const Mod& mod) { return Contains(mod.name, wanted) || Contains(mod.description, wanted); });
        for (const auto& setting : Registry::Settings()) {
            if (!setting->group.empty() && Contains(setting->label, wanted)) {
                if (!Online::DiscordLinked() && MenuSettingGroup(setting->group)) rows.push_back(ActionRow("Discord connection required: Menu customization", "Connect Discord to unlock this setting", [] { Online::StartDiscordLink(); }));
                else rows.push_back(SettingRow(*setting));
            }
        }
        if (wanted.empty()) return rows;
        if (Online::DiscordLinked()) for (Row& row : PickRows(Options::theme, "Uses this theme", wanted)) rows.push_back(std::move(row));
        for (Row& row : PickRows(Options::item, "Picks this for Spawn Item", wanted)) rows.push_back(std::move(row));
        for (Row& row : ButtonPickRows(Options::prefab, "Picks this for the prefab mods", wanted)) rows.push_back(std::move(row));
        return rows;
    }

    std::string Parent(const std::string& category) {
        for (const Page& page : Tree()) if (page.name == category) return page.parent;
        return kMain;
    }

    std::string Top(std::string category) {
        while (category != kMain && Parent(category) != kMain) category = Parent(category);
        return category;
    }

    bool RemotePress(const std::string& category, int index, const std::string& expected) {
        if (category.empty() || category.size() > 128 || index < 0 || index > 512) return false;
        std::vector<Row> rows = Rows(category);
        if (index >= static_cast<int>(rows.size())) return false;
        Row& row = rows[static_cast<std::size_t>(index)];
        if (row.ask || !row.click || row.mod || row.setting || !row.target.empty() || (!expected.empty() && row.label != expected)) return false;
        row.click();
        return true;
    }

    bool RemoteAsk(const std::string& category, int index, const std::string& text, const std::string& expected) {
        if (category.empty() || category.size() > 128 || text.empty() || text.size() > 512 || index < 0 || index > 512) return false;
        std::vector<Row> rows = Rows(category);
        if (index >= static_cast<int>(rows.size())) return false;
        Row& row = rows[static_cast<std::size_t>(index)];
        if (!row.ask || !row.ask->done || !row.target.empty() || (!expected.empty() && row.label != expected)) return false;
        row.ask->done(text);
        return true;
    }

    void Remember(const std::string& category) {
        const auto& tree = Tree();
        const auto found = std::find_if(tree.begin(), tree.end(), [&](const Page& page) { return page.name == category; });
        if (found != tree.end()) Options::lastCategory.Set(static_cast<float>(found - tree.begin()));
        else if (category == kMain) Options::lastCategory.Set(-1.0f);
    }

    std::string Remembered() {
        const int index = Options::lastCategory.Int();
        const auto& tree = Tree();
        return Options::rememberCategory.On() && index >= 0 && index < static_cast<int>(tree.size()) ? tree[index].name : kMain;
    }
}
