#include "BurgerBot.hpp"
#include "BotTalk.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"
#include "Giveaway.hpp"
#include "ItemMods.hpp"
#include "Monsters.hpp"
#include "Prefabs.hpp"
#include "RobotVoice.hpp"
#include "Sound.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"
#include "Speech.hpp"

#include <android/log.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

namespace BloodedVR::BurgerBot {
    using namespace Game;
    using BotBrain::Request;
    using BotBrain::Wish;

    namespace {
        constexpr const char* kVoice = "Blood Bot";
        constexpr double kSpawnGap = 0.12;
        constexpr double kSlowGap = 0.4;
        constexpr double kBagGap = 0.2;
        constexpr double kYoung = 1.5;
        constexpr double kBreak = 5.0;
        constexpr double kSlowTime = 60.0;
        constexpr std::size_t kMostLost = 3;
        constexpr int kMostForMe = 250;
        constexpr float kSpeakerRange = 3.0f;
        constexpr float kInFront = 0.9f;
        constexpr std::size_t kMostWaiting = 4;
        constexpr double kBeefGap = 25.0;
        constexpr std::size_t kMostKept = 250;

        struct Other {
            Ref<NetPlayer> player;
            std::string name;
        };

        std::vector<std::unique_ptr<Other>> others;

        struct FriendEntry {
            std::string id;
            int state = -1;
        };

        constexpr int kFriend = 0;
        constexpr int kOutgoingFriendRequest = 1;
        constexpr int kIncomingFriendRequest = 2;

        bool FriendEntries(std::vector<FriendEntry>& entries) {
            static BNM::Method<Il2CppObject*> getState = Find("App").GetMethod("get_state", 0);
            static BNM::Method<Il2CppObject*> getUser = Find("AppState").GetMethod("get_user", 0);
            static BNM::Method<Il2CppObject*> getFriends = Find("UserState").GetMethod("get_friends", 0);
            static BNM::Method<Il2CppObject*> getAll = Find("FriendsState").GetMethod("get_all", 0);
            if (!getState.IsValid() || !getUser.IsValid() || !getFriends.IsValid() || !getAll.IsValid()) return false;

            Il2CppObject* state = getState();
            Il2CppObject* user = state ? getUser[state]() : nullptr;
            Il2CppObject* friends = user ? getFriends[user]() : nullptr;
            Il2CppObject* all = friends ? getAll[friends]() : nullptr;
            if (!all) return false;

            BNM::Method<Il2CppObject*> getChildren = BNM::Class(all).GetMethod("get_childStateObjects", 0);
            BNM::Method<Il2CppObject*> getEnumerator = BNM::Class("System.Collections", "IEnumerable").GetMethod("GetEnumerator", 0);
            BNM::Method<bool> moveNext = BNM::Class("System.Collections", "IEnumerator").GetMethod("MoveNext", 0);
            BNM::Method<Il2CppObject*> getCurrent = BNM::Class("System.Collections", "IEnumerator").GetMethod("get_Current", 0);
            if (!getChildren.IsValid() || !getEnumerator.IsValid() || !moveNext.IsValid() || !getCurrent.IsValid()) return false;

            Il2CppObject* children = getChildren[all]();
            Il2CppObject* iterator = children ? getEnumerator[children]() : nullptr;
            if (!iterator) return false;

            while (moveNext[iterator]()) {
                Il2CppObject* entry = getCurrent[iterator]();
                if (!entry) continue;

                BNM::Method<BNM::Structures::Mono::String*> getUserID = BNM::Class(entry).GetMethod("get_userID", 0);
                BNM::Method<Il2CppObject*> getFriendshipState = BNM::Class(entry).GetMethod("get_friendshipState", 0);
                if (!getUserID.IsValid() || !getFriendshipState.IsValid()) continue;

                auto* userID = getUserID[entry]();
                Il2CppObject* stateValue = getFriendshipState[entry]();
                if (!userID || !stateValue) continue;

                BNM::Method<int> getValue = BNM::Class(stateValue).GetMethod("get_value", 0);
                if (!getValue.IsValid()) continue;

                std::string id = userID->str();
                if (!id.empty()) entries.push_back({std::move(id), getValue[stateValue]()});
            }
            return true;
        }

        bool ScheduleFriendCommand(Il2CppObject* command) {
            static BNM::Method<Il2CppObject*> schedule = Find("App").GetMethod("ScheduleCommand", 2);
            if (!command || !schedule.IsValid()) return false;
            return !BNM::TryInvoke([&] { schedule(command, true); }).IsValid();
        }

        int UpdateFriendship(const std::string& id, int state) {
            static BNM::Method<Il2CppObject*> update = Find("FriendCommands").GetMethod("UpdateFriendshipState", 2);
            if (!update.IsValid() || id.empty()) return 0;
            Il2CppObject* command = nullptr;
            if (BNM::TryInvoke([&] { command = update(BNM::CreateMonoString(id), state); }).IsValid()) return 0;
            return ScheduleFriendCommand(command) ? 1 : 0;
        }

        int BatchFriendCommand(const char* methodName, const std::vector<std::string>& userIDs) {
            if (userIDs.empty()) return 0;
            const BNM::Class stringType("System", "String");
            if (!stringType.IsValid()) return 0;
            auto* ids = stringType.NewArray<BNM::Structures::Mono::String*>(static_cast<int>(userIDs.size()));
            if (!ids) return 0;
            for (std::size_t i = 0; i < userIDs.size(); ++i) ids->GetData()[i] = BNM::CreateMonoString(userIDs[i]);

            BNM::Method<Il2CppObject*> makeCommand = Find("FriendCommands").GetMethod(methodName, 1);
            if (!makeCommand.IsValid()) return 0;
            Il2CppObject* command = nullptr;
            if (BNM::TryInvoke([&] { command = makeCommand(reinterpret_cast<Il2CppObject*>(ids)); }).IsValid()) return 0;
            return ScheduleFriendCommand(command) ? static_cast<int>(userIDs.size()) : 0;
        }

        std::string FriendRequestAction(Wish wish) {
            std::vector<FriendEntry> entries;
            if (!FriendEntries(entries)) return "The in-game friends list is not ready yet.";

            std::vector<std::string> incoming;
            std::vector<std::string> outgoing;
            for (const FriendEntry& entry : entries) {
                if (entry.state == kIncomingFriendRequest) incoming.push_back(entry.id);
                else if (entry.state == kOutgoingFriendRequest) outgoing.push_back(entry.id);
            }

            if (wish == Wish::AcceptFriendRequests) {
                int count = 0;
                for (const std::string& id : incoming) count += UpdateFriendship(id, kFriend);
                return count ? "Accepted " + BotTalk::Count(count, "friend request") + "." : "There are no incoming friend requests.";
            }
            if (wish == Wish::DeclineFriendRequests) {
                const int count = BatchFriendCommand("DeleteFriends", incoming);
                return count ? "Declined " + BotTalk::Count(count, "incoming friend request") + "." : "There are no incoming friend requests.";
            }
            if (wish == Wish::CancelFriendRequests) {
                const int count = BatchFriendCommand("DeleteFriends", outgoing);
                return count ? "Canceled " + BotTalk::Count(count, "pending friend request") + "." : "You have no outgoing pending requests.";
            }

            std::vector<std::string> add;
            std::vector<std::string> accept;
            for (const auto& other : others) {
                NetPlayer* remote = other ? other->player.Get() : nullptr;
                if (!remote || remote->IsMine()) continue;
                const std::string id = remote->UserID();
                if (id.empty()) continue;

                const auto found = std::find_if(entries.begin(), entries.end(), [&](const FriendEntry& entry) { return entry.id == id; });
                if (found == entries.end()) add.push_back(id);
                else if (found->state == kIncomingFriendRequest) accept.push_back(id);
            }
            const auto unique = [](std::vector<std::string>& ids) {
                std::sort(ids.begin(), ids.end());
                ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
            };
            unique(add);
            unique(accept);

            int accepted = 0;
            for (const std::string& id : accept) accepted += UpdateFriendship(id, kFriend);
            const int sent = BatchFriendCommand("AddFriends", add);
            if (!sent && !accepted) return "Nobody new in the lobby needs a friend request.";
            if (sent && accepted) return "Sent " + BotTalk::Count(sent, "friend request") + " and accepted " + BotTalk::Count(accepted, "incoming request") + ".";
            if (sent) return "Sent " + BotTalk::Count(sent, "friend request") + " to the lobby.";
            return "Accepted " + BotTalk::Count(accepted, "incoming friend request") + ".";
        }

        struct Order {
            std::string id;
            Vector3 place;
            int hue = -1;
            float size = 0.0f;
            int batch = 0;
            bool gift = false;
            bool again = false;
        };

        struct Job {
            std::vector<Request> requests;
            std::string speaker;
            bool mine = false;
        };

        struct Made {
            Ref<::Component> item;
            Order order;
            int batch = 0;
            double born = 0.0;
            bool lost = false;
        };

        struct Tally {
            int made = 0;
            int lost = 0;
            double shortest = 0.0;
        };

        std::deque<Order> orders;
        std::deque<Job> line;
        std::deque<Speech::Heard> turnLine;
        std::deque<std::unique_ptr<Made>> made;
        std::vector<Order> lost;
        Tally tally;
        std::optional<Vector3> cameFrom;
        std::string lastSaid;
        int batch = 0;
        double nextSpawn = 0.0;
        double breakSince = 0.0;
        double slowUntil = 0.0;
        double nextRequest = 0.0;
        double nextBeef = 0.0;
        Mod* mod = nullptr;
        Mod* control = nullptr;
        std::mutex textLock;
        std::string lastHeard;
        bool actionPreparing = false;
        int actionTicket = 0;

        bool BotOn() { return mod && mod->enabled.load(); }
        bool Listening() { return BotOn() || (control && control->enabled.load()); }

        double SpokenTime(const std::string& text) {
            return std::clamp(static_cast<double>(text.size()) * 0.065, 1.0, 8.0) + 0.5;
        }

        void PlayGenerated(const std::string& text, std::string audio, std::vector<std::int16_t> local) {
            if (!audio.empty()) {
                Speech::Deafen(SpokenTime(text));
                SoundBoard::PlayAudio(kVoice, audio);
            } else if (!local.empty()) {
                Speech::Deafen(static_cast<double>(local.size()) / RobotVoice::kRate + 0.5);
                SoundBoard::PlaySamples(kVoice, local, RobotVoice::kRate);
            } else {
                Runtime::Notify(Config::BotName(), text);
            }
        }

        void Speak(std::string text) {
            if (text.empty()) return;
            constexpr std::string_view mark = "{name}";
            const std::string name = Config::BotName();
            for (std::size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at + name.size())) text.replace(at, mark.size(), name);
            lastSaid = text;
            if (!Options::botVoice.On() || !SoundBoard::FreeFor(kVoice)) {
                Runtime::Notify(Config::BotName(), text);
                return;
            }
            std::thread([text] {
                std::vector<std::int16_t> local = RobotVoice::Say(text);
                PlayGenerated(text, {}, std::move(local));
            }).detach();
        }

        void SpeakAction(std::string text, std::function<void()> action) {
            lastSaid = text;
            const int ticket = ++actionTicket;
            std::thread([ticket, text = std::move(text), action = std::move(action)]() mutable {
                std::vector<std::int16_t> local = RobotVoice::Say(text);
                Runtime::Post([ticket, text = std::move(text), local = std::move(local), action = std::move(action)]() mutable {
                    if (ticket != actionTicket) return;
                    action();
                    PlayGenerated(text, {}, std::move(local));
                });
            }).detach();
        }

        ::Transform* HeadOf(Other* other) {
            NetPlayer* found = other ? other->player.Get() : nullptr;
            ::Transform* head = found ? found->Part("head") : nullptr;
            return head && head->Alive() ? head : nullptr;
        }

        Other* Speaker(const Speech::Heard& heard) {
            auto* source = heard.source ? static_cast<::Component*>(heard.source->Get()) : nullptr;
            Other* best = nullptr;
            if (source && source->Alive()) {
                const Vector3 place = source->GetTransform()->GetPosition();
                float closest = kSpeakerRange;
                for (const auto& other : others) {
                    ::Transform* head = HeadOf(other.get());
                    const float distance = head ? Vector3::Distance(head->GetPosition(), place) : closest;
                    if (distance >= closest) continue;
                    closest = distance;
                    best = other.get();
                }
            }
            return best || others.size() != 1 ? best : others.front().get();
        }

        Vector3 Before(::Transform* head) {
            Vector3 forward = head->GetForward();
            forward.y = 0.0f;
            forward = forward.sqrMagnitude() > 0.0001f ? Vector3::Normalize(forward) : Vector3(0.0f, 0.0f, 1.0f);
            return head->GetPosition() + forward * kInFront;
        }

        Other* Find(const std::string& name) {
            const auto found = std::find_if(others.begin(), others.end(), [&](const auto& other) { return other->name == name; });
            return name.empty() || found == others.end() ? nullptr : found->get();
        }

        std::string GoTo(Other* other) {
            if (!Options::botTeleport.On()) return "Teleporting is turned off.";
            ::Transform* head = HeadOf(other);
            if (!head) return "I can not find that player.";
            cameFrom = player->Head()->GetPosition();
            player->Teleport(head->GetPosition());
            return "Teleporting to " + other->name + ".";
        }

        std::string GoBack() {
            if (!Options::botTeleport.On()) return "Teleporting is turned off.";
            if (!cameFrom) return "I have not teleported yet.";
            const Vector3 target = *cameFrom;
            cameFrom = player->Head()->GetPosition();
            player->Teleport(target);
            return "Going back.";
        }

        Other* Nearest() {
            Other* best = nullptr;
            float closest = 0.0f;
            const Vector3 place = player->Head()->GetPosition();
            for (const auto& other : others) {
                ::Transform* head = HeadOf(other.get());
                const float distance = head ? Vector3::Distance(head->GetPosition(), place) : 0.0f;
                if (!head || (best && distance >= closest)) continue;
                closest = distance;
                best = other.get();
            }
            return best;
        }

        std::string WhereIs(const std::string& name, ::Transform* from) {
            ::Transform* head = HeadOf(Find(name));
            if (!head) return "I can not find that player.";
            if (head == from) return name + " is you.";
            const Vector3 way = head->GetPosition() - from->GetPosition();
            const Vector3 forward = from->GetForward();
            const float ahead = forward.x * way.x + forward.z * way.z;
            const float right = forward.z * way.x - forward.x * way.z;
            const int distance = static_cast<int>(std::lround(way.magnitude()));
            const std::string side = std::abs(ahead) >= std::abs(right) ? (ahead >= 0.0f ? "in front of you" : "behind you") : (right >= 0.0f ? "to your right" : "to your left");
            const std::string height = way.y > 4.0f ? ", and above you" : way.y < -4.0f ? ", and below you" : "";
            return name + " is " + BotTalk::Count(distance, "meter") + " " + side + height + ".";
        }

        std::string WhoIsHere() {
            if (others.empty()) return "Nobody is here but my boss.";
            std::vector<std::string> names;
            for (const auto& other : others) if (names.size() < 6) names.push_back(other->name);
            return "I see " + BotTalk::Count(static_cast<int>(others.size()), "player") + " and my boss. " + BotTalk::List(names) + ".";
        }

        std::string MenuToday() {
            std::vector<std::string> names;
            for (const char* kind : {"food", "weapon", "flying"}) {
                const std::vector<std::string> choices = BotBrain::Choices(kind);
                names.push_back(BotBrain::SpokenItem(choices[static_cast<std::size_t>(std::rand()) % choices.size()]));
            }
            return "I have " + BotBrain::Number(static_cast<int>(Data::items.size())) + " items. Today I like " + BotTalk::List(names) + ".";
        }

        void Drop() {
            orders.clear();
            lost.clear();
            for (const auto& entry : made) entry->order.again = true;
        }

        std::string Clean(bool all) {
            if (all) {
                const int count = Prefabs::CleanRoom();
                return count > 0 ? "I am taking ownership and cleaning up all " + BotTalk::Count(count, "item") + " in the room, including held items." :
                                   "I could not start room cleanup. Network ownership support is unavailable.";
            }
            std::erase_if(made, [](const auto& entry) { return !entry->item.Get() || !entry->item.Get()->Alive(); });
            if (made.empty()) return "There is nothing to clean.";
            const int newest = made.back()->batch;
            int gone = 0;
            int held = 0;
            for (const auto& entry : made) {
                if (!all && entry->batch != newest) continue;
                if (!Prefabs::Mine(entry->item.Get())) {
                    ++held;
                    continue;
                }
                ItemMods::Despawn(entry->item.Get());
                entry->batch = -1;
                ++gone;
            }
            std::erase_if(made, [](const auto& entry) { return entry->batch < 0; });
            if (gone == 0) return "Someone is holding that.";
            return "I cleaned up " + BotTalk::Count(gone, "item") + "." + (held > 0 ? " Someone is holding the rest." : "");
        }

        std::string Style(const Request& request) {
            const char* size = request.size == 0.0f ? "" : request.size > 0.0f ? "big " : "small ";
            for (const auto& [name, hue] : {std::pair("red ", 0), std::pair("orange ", 20), std::pair("gold ", 35), std::pair("yellow ", 42), std::pair("green ", 85), std::pair("cyan ", 128),
                                            std::pair("blue ", 165), std::pair("purple ", 195), std::pair("pink ", 225)}) {
                if (hue == request.hue) return std::string(size) + name;
            }
            return size;
        }

        std::string Choose(const std::vector<std::string>& choices, bool gift) {
            for (int tries = 0; tries < 30; ++tries) {
                const std::string& id = choices[static_cast<std::size_t>(std::rand()) % choices.size()];
                if (!SpawnGuard::Blocked(id) && !(gift && BotBrain::Harmful(id))) return id;
            }
            return {};
        }

        std::string Serve(const Request& request, const Job& job, ::Transform* head, std::string& problem) {
            const bool random = request.wish == Wish::RandomItem;
            const bool gift = !request.player.empty() && request.player != job.speaker;
            if (!random && SpawnGuard::Blocked(request.target)) return problem = "Sorry, that item is not safe.", "";
            if (!random && gift && BotBrain::Harmful(request.target)) return problem = "I do not give that to other players.", "";
            std::vector<::Transform*> places;
            if (request.player == BotBrain::kEveryone) {
                for (const auto& other : others) if (::Transform* found = HeadOf(other.get())) places.push_back(found);
                if (places.empty()) return problem = "Nobody else is here.", "";
            } else if (!request.player.empty()) {
                places.push_back(HeadOf(Find(request.player)));
                if (!places.back()) return problem = "I can not find that player.", "";
            } else {
                places.push_back(head);
            }
            const std::vector<std::string> choices = random ? (request.target.empty() ? Data::items : BotBrain::Choices(request.target)) : std::vector<std::string>{};
            const bool bag = BotBrain::IsBag(request.target);
            const int count = std::min(request.count, job.mine && !gift ? kMostForMe : Options::botMost.Int());
            std::string id = request.target;
            for (::Transform* place : places) {
                const Vector3 centre = Before(place);
                for (int i = 0; i < (places.size() > 1 ? 1 : count); ++i) {
                    if (random) id = Choose(choices, gift);
                    if (id.empty()) return problem = "Sorry, I am out of those.", "";
                    const Vector3 offset = places.size() > 1 ? Vector3() : ItemMods::Pile(static_cast<int>(orders.size())) * (bag ? 2.0f : 1.0f);
                    orders.push_back({id, centre + offset + Vector3(0.0f, 0.1f, 0.0f), request.hue, request.size, batch, gift});
                }
            }
            if (request.count > count && places.size() == 1) problem = "I can only make " + BotBrain::Number(count) + " at once.";
            const std::string style = bag ? "" : Style(request);
            const std::string name = style + (random && count > 1 ? "surprise" : BotBrain::SpokenItem(id));
            if (places.size() > 1) return "one " + (random ? style + "surprise" : name) + " for everyone";
            return BotTalk::Count(count, name) + (gift ? " for " + request.player : "");
        }

        std::string Act(const Request& request, const Job& job, ::Transform* head, Other* speaker, std::vector<std::string>& served) {
            switch (request.wish) {
                case Wish::ToSpeaker:
                    if (job.mine) return "You are already here.";
                    return speaker ? GoTo(speaker) : "I can not tell who you are.";
                case Wish::ToPlayer: return GoTo(Find(request.target));
                case Wish::NearestPlayer: return others.empty() ? "Nobody else is here." : GoTo(Nearest());
                case Wish::RandomPlayer: return others.empty() ? "Nobody else is here." : GoTo(others[static_cast<std::size_t>(std::rand()) % others.size()].get());
                case Wish::GoBack: return GoBack();
                case Wish::Clean: return Clean(request.target == "all");
                case Wish::AcceptFriendRequests: case Wish::DeclineFriendRequests: case Wish::CancelFriendRequests: case Wish::FriendLobby:
                    return FriendRequestAction(request.wish);
                case Wish::Monster:
                    if (!Options::botMonsters.On() || !Monsters::CanSpawn()) return "Monsters are not on the menu today.";
                    if (!request.player.empty() && request.player != job.speaker) return "I do not send monsters to other players.";
                    Monsters::Spawn(request.target, Before(head));
                    return "One " + BotBrain::SpokenMonster(request.target) + ", good luck.";
                case Wish::Item: case Wish::RandomItem: {
                    std::string problem;
                    std::string text = Serve(request, job, head, problem);
                    if (!text.empty()) served.push_back(std::move(text));
                    return problem;
                }
                default: return BotTalk::Chat(request);
            }
        }

        void Run(const Job& job, bool cueSpoken = false) {
            Other* speaker = Find(job.speaker);
            ::Transform* head = HeadOf(speaker);
            if (!head) head = player->Head();
            nextRequest = Runtime::Now() + Options::botWait.Float();
            ++batch;
            std::vector<std::string> served;
            std::string rest;
            for (const Request& request : job.requests) {
                const std::string text = Act(request, job, head, speaker, served);
                if (!text.empty()) rest += (rest.empty() ? "" : " ") + text;
            }
            std::string text;
            if (!served.empty()) {
                const bool friendly = speaker && std::rand() % 3 == 0;
                text = BotTalk::List(served) + (friendly ? ", for my friend " + speaker->name + "." : BotTalk::Pick({", coming right up.", ", enjoy.", ", hot and fresh.", ", order up."}));
            }
            const std::string response = text + (text.empty() || rest.empty() ? "" : " ") + rest;
            if (cueSpoken) {
                if (!response.empty()) Runtime::Notify(Config::BotName(), response);
            } else {
                Speak(response);
            }
        }

        std::string Reply(const Request& request, const Speech::Heard& heard, Other* speaker, ::Transform* head) {
            switch (request.wish) {
                case Wish::Repeat: return lastSaid.empty() ? "I did not say anything." : lastSaid;
                case Wish::Time: {
                    const std::time_t now = std::time(nullptr);
                    std::tm local{};
                    localtime_r(&now, &local);
                    return "It is " + BotTalk::Clock(local.tm_hour, local.tm_min) + ".";
                }
                case Wish::MyName: return heard.mine ? "You are my boss." : speaker ? "You are " + speaker->name + "." : "I can not tell who you are.";
                case Wish::WhoIsHere: return WhoIsHere();
                case Wish::WhereIs: return WhereIs(request.target, head);
                case Wish::Menu: return MenuToday();
                default: return BotTalk::Chat(request);
            }
        }

        bool Works(const Request& request) {
            switch (request.wish) {
                case Wish::Item: case Wish::RandomItem: case Wish::Monster: case Wish::ToPlayer: case Wish::ToSpeaker: case Wish::NearestPlayer: case Wish::RandomPlayer: case Wish::GoBack: case Wish::Clean:
                case Wish::AcceptFriendRequests: case Wish::DeclineFriendRequests: case Wish::CancelFriendRequests: case Wish::FriendLobby: return true;
                default: return false;
            }
        }

        std::string ActionCue(const Job& job) {
            for (const Request& request : job.requests) {
                switch (request.wish) {
                    case Wish::Item: case Wish::RandomItem: return "Coming right up.";
                    case Wish::Monster: return "Sending a monster.";
                    case Wish::ToPlayer: case Wish::ToSpeaker: case Wish::NearestPlayer: case Wish::RandomPlayer: return "Teleporting now.";
                    case Wish::GoBack: return "Going back.";
                    case Wish::Clean: return "Cleaning up.";
                    case Wish::AcceptFriendRequests: return "Accepting friend requests.";
                    case Wish::DeclineFriendRequests: return "Declining friend requests.";
                    case Wish::CancelFriendRequests: return "Canceling pending requests.";
                    case Wish::FriendLobby: return "Adding the lobby players.";
                    default: break;
                }
            }
            return "Okay, doing that now.";
        }

        void QueueRun(const Job& job) {
            if (!Options::botVoice.On() || !SoundBoard::FreeFor(kVoice) || actionPreparing) return Run(job);
            actionPreparing = true;
            SpeakAction(ActionCue(job), [job] {
                actionPreparing = false;
                Run(job, true);
            });
        }

        bool Rival(const Other* other) {
            std::string letters;
            if (other) for (const char c : other->name) if (std::isalpha(static_cast<unsigned char>(c))) letters += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return letters.find("bluestar") != std::string::npos;
        }

        void TurnEverythingOff() {
            for (const auto& entry : Registry::Mods()) if (entry.get() != control) Runtime::SetEnabled(*entry, false, false);
            Runtime::Notify("Disabled", "All mods except " + control->name);
        }

        void Turn(const Request& request) {
            if (request.wish == Wish::UnknownMod) return Runtime::Notify("I don't know that mod", request.target);
            if (request.target == BotBrain::kEveryone) return TurnEverythingOff();
            const auto& mods = Registry::Mods();
            const auto found = std::find_if(mods.begin(), mods.end(), [&](const auto& entry) { return entry->name == request.target; });
            if (found == mods.end()) return;
            Mod& target = **found;
            const bool on = target.enabled.load();
            if (target.type != ModType::Togglable && request.count == BotBrain::kTurnOff) return Runtime::Notify(target.name, "This is a button, say \"press\" to use it");
            if (target.type == ModType::Togglable && request.count == static_cast<int>(on)) return Runtime::Notify(on ? "Already on" : "Already off", target.name);
            Sound::Pressed();
            Runtime::Press(target);
        }

        void TurnModsNow(const Speech::Heard& heard) {
            if (!heard.mine) {
                if (BotOn()) Speak("Only my boss can do that.");
                return;
            }
            {
                std::scoped_lock guard(textLock);
                lastHeard = heard.text;
            }
            for (const Request& request : heard.requests) Turn(request);
        }

        std::string TurnCue(const Speech::Heard& heard) {
            if (heard.requests.size() != 1) return "Okay, changing those settings now.";
            const Request& request = heard.requests.front();
            if (request.wish == Wish::UnknownMod) return "I do not know that mod.";
            if (request.target == BotBrain::kEveryone) return "Turning everything off.";
            if (request.count == BotBrain::kTurnOff) return "Turning off " + request.target + ".";
            if (request.count == BotBrain::kTurnOn) return "Turning on " + request.target + ".";
            return "Toggling " + request.target + ".";
        }

        void TurnMods(const Speech::Heard& heard) {
            if (!heard.mine || !Options::botVoice.On()) return TurnModsNow(heard);
            if (actionPreparing) {
                if (turnLine.size() < kMostWaiting) turnLine.push_back(heard);
                else Runtime::Notify(Config::BotName(), "Please wait, I am still speaking.");
                return;
            }
            if (!SoundBoard::FreeFor(kVoice)) return TurnModsNow(heard);
            actionPreparing = true;
            SpeakAction(TurnCue(heard), [heard] {
                actionPreparing = false;
                TurnModsNow(heard);
            });
        }

        void NextTurn() {
            if (actionPreparing || turnLine.empty()) return;
            Speech::Heard heard = std::move(turnLine.front());
            turnLine.pop_front();
            TurnMods(heard);
        }

        void Handle(const Speech::Heard& heard) {
            if (heard.requests.empty()) return;
            const Wish first = heard.requests.front().wish;
            if (first == Wish::Switch || first == Wish::UnknownMod) return TurnMods(heard);
            const bool friendCommand = first == Wish::AcceptFriendRequests || first == Wish::DeclineFriendRequests
                    || first == Wish::CancelFriendRequests || first == Wish::FriendLobby;
            if (friendCommand && !heard.mine) return;
            if (!BotOn() || (heard.mine && !Options::botHearMe.On())) {
                if (heard.mine && (first == Wish::Listen || first == Wish::Confused)) Runtime::Notify(Config::BotName(), "Say \"turn on\" or \"turn off\" and the name of a mod");
                return;
            }
            const bool rival = !heard.mine && Options::botBeef.On() && Rival(Speaker(heard));
            const bool overheard = heard.requests.front().target == BotBrain::kOverheard;
            if (rival || overheard) {
                const double now = Runtime::Now();
                if (!Options::botBeef.On() || now < nextBeef) return;
                nextBeef = now + kBeefGap;
                return Speak(BotTalk::Chat({rival ? Wish::Beef : heard.requests.front().wish}));
            }
            {
                std::scoped_lock guard(textLock);
                lastHeard = heard.text;
            }
            Other* speaker = heard.mine ? nullptr : Speaker(heard);
            Runtime::Notify(Config::BotName(), (heard.mine ? "You" : speaker ? speaker->name : "Someone") + ": " + heard.text);
            ::Transform* head = HeadOf(speaker);
            if (!head) head = player->Head();

            if (std::none_of(heard.requests.begin(), heard.requests.end(), Works)) {
                const Request& request = heard.requests.front();
                if (request.wish == Wish::Quiet || request.wish == Wish::Cancel) {
                    Drop();
                    line.clear();
                }
                if (request.wish == Wish::Quiet) return SoundBoard::Stop();
                return Speak(Reply(request, heard, speaker, head));
            }
            Job job{heard.requests, speaker ? speaker->name : "", heard.mine};
            if (line.empty() && orders.empty() && Runtime::Now() >= nextRequest && !actionPreparing) return QueueRun(job);
            if (line.size() >= kMostWaiting) return Speak("Please wait, the grill is full.");
            line.push_back(std::move(job));
        }

        void NextJob() {
            if (actionPreparing || line.empty() || !orders.empty() || Runtime::Now() < nextRequest) return;
            const Job job = std::move(line.front());
            line.pop_front();
            QueueRun(job);
        }

        void SpawnNext() {
            const double now = Runtime::Now();
            if (orders.empty() || now < nextSpawn || !SpawnPace::Ready()) return;
            const Order order = std::move(orders.front());
            orders.pop_front();
            const bool bag = BotBrain::IsBag(order.id);
            const Giveaway::Kind kind = order.id == BotBrain::kMoneyBag ? Giveaway::Kind::Money : Giveaway::Kind::Giveaway;
            nextSpawn = now + (now < slowUntil ? kSlowGap : bag ? kBagGap : kSpawnGap);
            const bool styled = order.hue >= 0 || order.size != 0.0f;
            ::Component* item = bag ? Giveaway::Spawn(order.place, order.gift, kind)
                              : styled ? ItemMods::SpawnStyled(order.id, order.place, Quaternion(), std::max(order.hue, 0), order.hue >= 0 ? 127 : 0, order.size)
                                       : ItemMods::Spawn(order.id, order.place, Quaternion());
            if (!item) return Drop();
            if (!bag) ItemMods::Hold(item, true);
            auto entry = std::make_unique<Made>();
            entry->item.Set(item);
            entry->order = order;
            entry->batch = order.batch;
            entry->born = now;
            made.push_back(std::move(entry));
            ++tally.made;
            if (made.size() > kMostKept) made.pop_front();
        }

        void Retry(Order order) {
            if (order.again) return;
            order.again = true;
            orders.push_front(std::move(order));
        }

        void WatchNew() {
            const double now = Runtime::Now();
            const auto young = [now](const auto& entry) { return now - entry->born < kYoung; };
            for (auto entry = made.rbegin(); entry != made.rend() && young(*entry); ++entry) {
                Made& item = **entry;
                if (item.lost || Prefabs::Exists(item.item.Get())) continue;
                item.lost = true;
                const double age = now - item.born;
                tally.shortest = tally.lost ? std::min(tally.shortest, age) : age;
                ++tally.lost;
                if (item.born < breakSince) Retry(item.order);
                else lost.push_back(item.order);
            }
            if (lost.size() >= kMostLost) {
                const bool tried = now < slowUntil;
                __android_log_print(ANDROID_LOG_WARN, "Blooded.AC", "bot items: %d made, %d gone by themselves (shortest %.2f s), %d waiting, %s", tally.made, tally.lost, tally.shortest,
                                    static_cast<int>(orders.size()), tried ? "stopping" : "slowing down");
                breakSince = now;
                if (tried) {
                    Drop();
                    return Speak("The room keeps taking my items away, so I stopped. Clean up first, or try again later.");
                }
                nextSpawn = now + kBreak;
                slowUntil = nextSpawn + kSlowTime;
                for (Order& order : lost) Retry(std::move(order));
                lost.clear();
                return Runtime::Notify(Config::BotName(), "The room removed some items, so the rest comes slower");
            }
            if (!orders.empty() || (!made.empty() && young(made.back()))) return;
            lost.clear();
            if (tally.made > 0) __android_log_print(ANDROID_LOG_INFO, "Blooded.AC", "bot items: %d made, %d gone by themselves (shortest %.2f s)", tally.made, tally.lost, tally.shortest);
            tally = {};
        }

        void Close() {
            ++actionTicket;
            actionPreparing = false;
            Drop();
            line.clear();
            turnLine.clear();
            made.clear();
            cameFrom.reset();
        }
    }

    void Update(const std::vector<NetPlayer*>& present) {
        others.clear();
        if (!Listening()) return;
        std::vector<std::string> controls;
        for (const auto& entry : Registry::Mods()) if (entry->available.load()) controls.push_back(entry->name);
        Speech::SetMods(controls);
        std::vector<std::string> names;
        for (NetPlayer* entry : BotOn() ? present : std::vector<NetPlayer*>{}) {
            auto other = std::make_unique<Other>();
            other->player.Set(entry);
            other->name = entry->DisplayName();
            names.push_back(other->name);
            others.push_back(std::move(other));
        }
        std::sort(names.begin(), names.end());
        Speech::SetPlayers(names);
    }

    void Tick() {
        const bool listening = Listening();
        if (listening) Speech::SetName(Config::BotName());
        Speech::Hear(BotOn(), listening && (control->enabled.load() || Options::botHearMe.On()));
        if (!listening) return;
        try {
            for (const Speech::Heard& heard : Speech::Take()) Handle(heard);
            WatchNew();
            NextTurn();
            NextJob();
            SpawnNext();
        } catch (const std::exception& error) {
            Drop();
            line.clear();
            Runtime::Notify(Config::BotName(), error.what());
        }
    }

    void Forget() {
        Drop();
        made.clear();
    }

    void SpeakText(const std::string& text) {
        std::string spoken = text.substr(0, 240);
        while (!spoken.empty() && std::isspace(static_cast<unsigned char>(spoken.front()))) spoken.erase(spoken.begin());
        while (!spoken.empty() && std::isspace(static_cast<unsigned char>(spoken.back()))) spoken.pop_back();
        if (spoken.empty()) return;
        Runtime::Post([spoken = std::move(spoken)] { Speak(spoken); });
    }

    std::string Status() { return Speech::Status(); }

    std::string LastHeard() {
        std::scoped_lock guard(textLock);
        return lastHeard;
    }

    std::string WakeWords() { return Listening() ? Speech::WakeWords() : std::string(); }

    void Register() {
        mod = &Registry::AddToggle(Category::kBloodBot, Category::kBloodBot, "Say \"Blood Bot, spawn a banana\" or \"Blood Bot, TP to me\"", [] {}, {}, Close);
        mod->supported = [] { return ItemMods::CanSpawn() && Speech::CanHear(); };
        control = &Registry::AddToggle(Category::kBloodBot, "Voice Control", "Say \"Blood Bot, turn on Noclip\" to switch mods. Listens only to you, also without Blood Bot", [] {});
        control->supported = Speech::CanHear;
        Registry::AddButton(Category::kBloodBot, "Test Voice", "The bot introduces itself through your mic",
                            [] { Speak("Hello, I am {name}. Say {name}, and then what you want."); });
    }
}
