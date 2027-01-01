#include "BurgerBot.hpp"
#include "BotTalk.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"
#include "Giveaway.hpp"
#include "ItemMods.hpp"
#include "Online.hpp"
#include "Inventions.hpp"
#include "Prefabs.hpp"
#include "RobotVoice.hpp"
#include "Sound.hpp"
#include "SpawnGuard.hpp"
#include "SpawnPace.hpp"
#include "Speech.hpp"

#include <android/log.h>
#include <json.hpp>

#include <algorithm>
#include <atomic>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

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

        struct Order {
            std::string id;
            Vector3 place;
            int hue = -1;
            float size = 0.0f;
            int batch = 0;
            bool gift = false;
            bool again = false;
            std::vector<ItemMods::Style> contents;
        };

        struct Job {
            std::vector<Request> requests;
            std::string speaker;
            bool mine = false;
            std::string reply;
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

        std::vector<std::unique_ptr<Other>> others;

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
        std::mutex speechLock;
        std::deque<std::string> pendingSpeech;
        std::atomic<bool> speechPreparing{false};
        std::string lastHeard;
        bool actionPreparing = false;
        int actionTicket = 0;
        bool fishUnavailableNotified = false;

        bool BotOn() { return mod && mod->enabled.load(); }
        bool Listening() { return BotOn() || (control && control->enabled.load()); }

        double SpokenTime(const std::string& text) {
            return std::clamp(static_cast<double>(text.size()) * 0.065, 1.0, 8.0) + 0.5;
        }

        std::string DecodeBase64(const std::string& encoded) {
            static const auto table = [] {
                std::array<std::int16_t, 256> values{};
                values.fill(-1);
                const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
                for (std::size_t i = 0; i < alphabet.size(); ++i) values[static_cast<unsigned char>(alphabet[i])] = static_cast<std::int16_t>(i);
                return values;
            }();

            std::string decoded;
            decoded.reserve(encoded.size() * 3 / 4);
            std::uint32_t buffer = 0;
            int bits = 0;
            for (const unsigned char character : encoded) {
                if (character == '=') break;
                if (std::isspace(character)) continue;
                const std::int16_t value = table[character];
                if (value < 0) return {};
                buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
                bits += 6;
                if (bits >= 8) {
                    bits -= 8;
                    decoded.push_back(static_cast<char>((buffer >> bits) & 0xFF));
                    buffer &= bits ? (1u << bits) - 1u : 0u;
                }
            }
            return decoded;
        }

        void PlayGenerated(const std::string& text, std::string audio, std::vector<std::int16_t> local, bool releaseSpeech = false) {
            if (!audio.empty()) {
                Speech::Deafen(SpokenTime(text));
                const std::string decoded = DecodeBase64(audio);
                if (decoded.empty()) {
                    if (releaseSpeech) speechPreparing.store(false);
                    Runtime::Notify(Config::BotName(), "Fish Audio returned invalid MP3 data.");
                    return;
                }
                SoundBoard::PlayAudio(kVoice, decoded);
            } else if (!local.empty()) {
                Speech::Deafen(static_cast<double>(local.size()) / RobotVoice::kRate + 0.5);
                SoundBoard::PlaySamples(kVoice, local, RobotVoice::kRate);
            } else {
                Runtime::Notify(Config::BotName(), text);
            }
            if (releaseSpeech) speechPreparing.store(false);
        }

        void QueueSpeech(std::string text) {
            std::scoped_lock guard(speechLock);
            if (pendingSpeech.size() >= 16) pendingSpeech.pop_front();
            pendingSpeech.push_back(std::move(text));
        }

        void Speak(std::string text) {
            if (text.empty()) return;
            constexpr std::string_view mark = "{name}";
            const std::string name = Config::BotName();
            for (std::size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at + name.size())) text.replace(at, mark.size(), name);
            lastSaid = text;
            if (!Options::botVoice.On()) {
                Runtime::Notify(Config::BotName(), text);
                return;
            }
            if (speechPreparing.exchange(true)) {
                QueueSpeech(std::move(text));
                return;
            }
            if (SoundBoard::Playing(kVoice) || !SoundBoard::FreeFor(kVoice)) {
                speechPreparing.store(false);
                QueueSpeech(std::move(text));
                return;
            }
            if (Options::botVoiceProvider.Int() == 1) {
                if (!Online::FishVoiceEnabled()) {
                    if (!fishUnavailableNotified) {
                        Runtime::Notify("Fish Audio", "Fish Audio is not configured or enabled on the webserver. Using Original voice.");
                        fishUnavailableNotified = true;
                    }
                } else {
                    Online::BotVoice(text, [text](bool worked, const std::string& problem, const std::string& audio) {
                        if (worked && !audio.empty()) {
                            PlayGenerated(text, audio, {}, true);
                            return;
                        }
                        Runtime::Notify("Fish Audio", problem.empty() ? "Voice generation failed. Using Original voice." : problem);
                        std::thread([text] {
                            std::vector<std::int16_t> local = RobotVoice::Say(text);
                            PlayGenerated(text, {}, std::move(local), true);
                        }).detach();
                    });
                    return;
                }
            }
            std::thread([text] {
                std::vector<std::int16_t> local = RobotVoice::Say(text);
                PlayGenerated(text, {}, std::move(local), true);
            }).detach();
        }

        void NextSpeech() {
            if (!Options::botVoice.On() || actionPreparing || speechPreparing.load() || SoundBoard::Playing(kVoice) || !SoundBoard::FreeFor(kVoice)) return;
            std::string text;
            {
                std::scoped_lock guard(speechLock);
                if (pendingSpeech.empty()) return;
                text = std::move(pendingSpeech.front());
                pendingSpeech.pop_front();
            }
            Speak(std::move(text));
        }

        void SpeakAction(std::string text, std::function<void()> action) {
            lastSaid = text;
            const int ticket = ++actionTicket;
            if (Options::botVoiceProvider.Int() == 1 && Online::FishVoiceEnabled()) {
                Online::BotVoice(text, [ticket, text = std::move(text), action = std::move(action)](bool worked, const std::string&, const std::string& audio) mutable {
                    if (ticket != actionTicket) return;
                    if (worked && !audio.empty()) {
                        action();
                        PlayGenerated(text, audio, {});
                        return;
                    }
                    std::thread([ticket, text = std::move(text), action = std::move(action)]() mutable {
                        std::vector<std::int16_t> local = RobotVoice::Say(text);
                        Runtime::Post([ticket, text = std::move(text), local = std::move(local), action = std::move(action)]() mutable {
                            if (ticket != actionTicket) return;
                            action();
                            PlayGenerated(text, {}, std::move(local));
                        });
                    }).detach();
                });
                return;
            }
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

        std::vector<ItemMods::Style> CanopyCardContents() {
            std::vector<ItemMods::Style> contents;
            for (const std::string& id : Data::items) {
                if (id.starts_with("item_canopycard_")) contents.push_back({id});
            }
            return contents;
        }

        std::vector<ItemMods::Style> VHSTapeContents() {
            std::vector<ItemMods::Style> contents;
            for (const std::string& id : Data::items) {
                if (id == "item_quest_vhs" || id.starts_with("item_quest_vhs_")) contents.push_back({id});
            }
            return contents;
        }

        std::string Serve(const Request& request, const Job& job, ::Transform* head, std::string& problem) {
            const bool random = request.wish == Wish::RandomItem;
            const bool canopyCards = request.target == BotBrain::kCanopyCardsBag;
            const bool vhsTapes = request.target == BotBrain::kVHSTapesBag;
            const bool gift = !request.player.empty() && request.player != job.speaker;
            if ((canopyCards || vhsTapes) && !Giveaway::CanFill()) return problem = "I cannot fill a large backpack in this game version.", "";
            if (!random && !canopyCards && !vhsTapes && SpawnGuard::Blocked(request.target)) return problem = "Sorry, that item is not safe.", "";
            if (!random && !canopyCards && !vhsTapes && gift && BotBrain::Harmful(request.target)) return problem = "I do not give that to other players.", "";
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
            if (vhsTapes) {
                const std::vector<ItemMods::Style> contents = VHSTapeContents();
                if (contents.empty()) return problem = "I could not find any VHS tapes in the item list.", "";
                const std::size_t bagCount = (contents.size() + Giveaway::kMaxBagItems - 1) / Giveaway::kMaxBagItems;
                for (::Transform* place : places) {
                    const Vector3 centre = Before(place);
                    std::size_t bagIndex = 0;
                    for (std::size_t first = 0; first < contents.size(); first += Giveaway::kMaxBagItems) {
                        const std::size_t last = std::min(first + Giveaway::kMaxBagItems, contents.size());
                        Order order;
                        order.id = BotBrain::kVHSTapesBag;
                        order.place = centre + ItemMods::Pile(static_cast<int>(bagIndex++)) * 2.0f + Vector3(0.0f, 0.1f, 0.0f);
                        order.batch = batch;
                        order.gift = gift;
                        order.contents.assign(contents.begin() + static_cast<std::ptrdiff_t>(first), contents.begin() + static_cast<std::ptrdiff_t>(last));
                        orders.push_back(std::move(order));
                    }
                }
                const std::string bags = bagCount == 1 ? "one large backpack" : BotBrain::Number(static_cast<int>(bagCount)) + " large backpacks";
                const std::string set = bags + " with all " + BotBrain::Number(static_cast<int>(contents.size())) + " VHS tapes, 30 per bag";
                return places.size() > 1 ? "A full set for everyone: " + set + " each" : set + (gift ? " for " + request.player : "");
            }
            const std::vector<std::string> choices = random ? (request.target.empty() ? Data::items : BotBrain::Choices(request.target)) : std::vector<std::string>{};
            const bool bag = BotBrain::IsBag(request.target);
            const int count = canopyCards ? 1 : std::min(request.count, job.mine && !gift ? kMostForMe : Options::botMost.Int());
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
            const std::string name = canopyCards ? "golden bag with all " + BotBrain::Number(static_cast<int>(CanopyCardContents().size())) + " canopy cards"
                                                 : style + (random && count > 1 ? "surprise" : BotBrain::SpokenItem(id));
            if (places.size() > 1) return "one " + (random ? style + "surprise" : name) + " for everyone";
            return BotTalk::Count(count, name) + (gift ? " for " + request.player : "");
        }

        void Turn(const Request& request);

        std::string Act(const Request& request, const Job& job, ::Transform* head, Other* speaker, std::vector<std::string>& served) {
            switch (request.wish) {
                case Wish::Switch:
                    if (!job.mine) return "Only my boss can change mods.";
                    Turn(request);
                    return {};
                case Wish::Quiet:
                    SoundBoard::Stop();
                    return {};
                case Wish::Cancel:
                    Drop();
                    line.clear();
                    SoundBoard::Stop();
                    return "Cancelled.";
                case Wish::Repeat:
                    return lastSaid.empty() ? "I did not say anything." : lastSaid;
                case Wish::MyName:
                    return job.mine ? "You are my boss." : speaker ? "You are " + speaker->name + "." : "I can not tell who you are.";
                case Wish::WhoIsHere:
                    return WhoIsHere();
                case Wish::WhereIs:
                    return WhereIs(request.target, head);
                case Wish::Menu:
                    return MenuToday();
                case Wish::ToSpeaker:
                    if (job.mine) return "You are already here.";
                    return speaker ? GoTo(speaker) : "I can not tell who you are.";
                case Wish::ToPlayer: return GoTo(Find(request.target));
                case Wish::NearestPlayer: return others.empty() ? "Nobody else is here." : GoTo(Nearest());
                case Wish::RandomPlayer: return others.empty() ? "Nobody else is here." : GoTo(others[static_cast<std::size_t>(std::rand()) % others.size()].get());
                case Wish::GoBack: return GoBack();
                case Wish::Clean: return Clean(request.target == "all");
                case Wish::Recovery: return Inventions::CaptureRecovery();
                case Wish::Invention: {
                    if (request.count > 250) return "I can only fit 250 items in one invention.";
                    const std::string name = Inventions::SpawnCustom(request.target, request.count, request.layout);
                    if (name.empty()) return "I could not build that invention.";
                    served.push_back(name);
                    return {};
                }
                case Wish::Item: case Wish::RandomItem: {
                    std::string problem;
                    std::string text = Serve(request, job, head, problem);
                    if (!text.empty()) served.push_back(std::move(text));
                    return problem;
                }
                default: return BotTalk::Chat(request);
            }
        }

        void Run(const Job& job) {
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
            std::string text = job.reply;
            if (!served.empty() && text.empty()) {
                text = "Spawned " + BotTalk::List(served) + ".";
            }
            const std::string response = text + (text.empty() || rest.empty() ? "" : " ") + rest;
            Speak(response);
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

        bool Automatic(const Request& request) {
            switch (request.wish) {
                case Wish::ToPlayer:
                case Wish::ToSpeaker:
                case Wish::NearestPlayer:
                case Wish::RandomPlayer:
                case Wish::GoBack:
                case Wish::Clean:
                case Wish::Recovery:
                case Wish::Cancel:
                case Wish::Repeat:
                case Wish::Menu:
                case Wish::WhereIs:
                case Wish::WhoIsHere:
                case Wish::MyName:
                case Wish::Quiet:
                    return true;
                default:
                    return false;
            }
        }

        bool ItemOrder(const Request& request) {
            return request.wish == Wish::Item || request.wish == Wish::RandomItem ||
                   request.wish == Wish::Maybe || request.wish == Wish::UnknownItem;
        }

        bool AIConversation(const Request& request) {
            return request.wish == Wish::Joke || request.wish == Wish::Fact ||
                   request.wish == Wish::Sing || request.wish == Wish::EightBall ||
                   request.wish == Wish::Invention;
        }

        std::string AIText(const std::vector<Request>& requests) {
            std::string prompt;
            for (const Request& request : requests) {
                std::string part;
                switch (request.wish) {
                    case Wish::Joke: part = "Tell me a joke."; break;
                    case Wish::Fact: part = "Tell me an interesting fact."; break;
                    case Wish::Sing: part = "Sing me a short song."; break;
                    case Wish::EightBall: part = "Give me a magic eight-ball answer."; break;
                    case Wish::Invention:
                        part = "Create an invention using " + BotBrain::Number(request.count) + " " +
                               BotBrain::SpokenItem(request.target) + " arranged in a " + request.layout + ".";
                        break;
                    default: break;
                }
                if (!part.empty()) prompt += (prompt.empty() ? "" : " ") + part;
            }
            return prompt;
        }

        void QueueRun(const Job& job) {
            Run(job);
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
            if (speechPreparing.load() || SoundBoard::Playing(kVoice) || !SoundBoard::FreeFor(kVoice)) {
                TurnModsNow(heard);
                Speak(TurnCue(heard));
                return;
            }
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

        void AskAI(const Speech::Heard& heard, const std::string& speakerName) {
            if (!Online::BotAIEnabled()) {
                Speak("Blood Bot AI is not enabled. Ask a server admin to enable it.");
                return;
            }
            std::vector<Online::BotItem> catalog;
            catalog.reserve(Data::items.size());
            for (const std::string& id : Data::items) {
                const auto display = Data::itemNames.find(id);
                catalog.emplace_back(id, display == Data::itemNames.end() ? id : display->second);
            }
            std::vector<std::string> playerNames;
            for (const auto& other : others) playerNames.push_back(other->name);
            std::vector<std::string> modNames;
            for (const auto& entry : Registry::Mods()) if (entry->available.load()) modNames.push_back(entry->name);
            Online::BotAI(heard.text, speakerName, catalog, playerNames, modNames, [heard, speakerName](bool worked, const std::string& problem, const std::string& response) {
                if (!worked) {
                    Speak("My AI could not help right now. " + (problem.empty() ? std::string("Try again in a moment.") : problem));
                    return;
                }
                const nlohmann::json result = nlohmann::json::parse(response, nullptr, false);
                if (!result.is_object()) {
                    Speak("My AI sent back an invalid response. Try saying that another way.");
                    return;
                }
                const std::string reply = result.value("reply", std::string());
                const bool actionRequired = result.value("action_required", false);
                std::vector<Request> requests;
                std::string inventionResult;
                const auto actions = result.find("actions");
                if (actions != result.end() && actions->is_array()) {
                    for (const auto& action : *actions) {
                        if (!action.is_object()) continue;
                        const std::string type = action.value("type", std::string());
                        if (type == "spawn" || type == "random") continue;
                        if (type == "spawn" || type == "random") {
                            Request request;
                            request.wish = type == "random" ? Wish::RandomItem : Wish::Item;
                            const std::string id = type == "random" ? "random" : action.value("item_id", std::string());
                            const bool special = BotBrain::IsBag(id);
                            if (type == "random") {
                                request.target = action.value("category", std::string());
                            } else {
                                if (id.empty() || (!special && std::find(Data::items.begin(), Data::items.end(), id) == Data::items.end()) ||
                                    (!special && SpawnGuard::Blocked(id))) continue;
                                request.target = id;
                            }
                            request.count = std::clamp(action.value("count", 1), 1, 250);
                            request.hue = std::clamp(action.value("hue", -1), -1, 255);
                            request.size = std::clamp(action.value("size", 0.0f), -0.8f, 1.0f);
                            std::string recipient = action.value("player", std::string());
                            if (recipient == "*" || recipient == "everyone") request.player = BotBrain::kEveryone;
                            else if (!recipient.empty()) {
                                if (!Find(recipient)) continue;
                                request.player = recipient;
                            }
                            requests.push_back(std::move(request));
                        } else if (type == "invention" && inventionResult.empty()) {
                            const auto root = action.find("rootItem");
                            if (root == action.end() || !root->is_object()) continue;
                            const std::string name = action.value("name", std::string("AI Invention"));
                            inventionResult = Inventions::SpawnGenerated(name, root->dump());
                        } else if (type == "teleport") {
                            const std::string target = action.value("target", std::string());
                            Request request;
                            if (target == "speaker" || target == "me") request.wish = Wish::ToSpeaker;
                            else if (target == "nearest") request.wish = Wish::NearestPlayer;
                            else if (target == "random") request.wish = Wish::RandomPlayer;
                            else if (target == "back") request.wish = Wish::GoBack;
                            else if (Find(target)) request.wish = Wish::ToPlayer, request.target = target;
                            else continue;
                            requests.push_back(std::move(request));
                        } else if (type == "mod") {
                            const std::string name = action.value("name", std::string());
                            const std::string operation = action.value("operation", std::string());
                            Request request;
                            request.wish = Wish::Switch;
                            request.target = name;
                            if (name == "all" && operation == "off") {
                                request.target = BotBrain::kEveryone;
                                request.count = BotBrain::kTurnOff;
                            } else {
                                const auto& mods = Registry::Mods();
                                const auto found = std::find_if(mods.begin(), mods.end(), [&](const auto& entry) {
                                    return entry->available.load() && entry->name == name;
                                });
                                if (found == mods.end()) continue;
                                request.count = operation == "on" ? BotBrain::kTurnOn :
                                                operation == "off" ? BotBrain::kTurnOff :
                                                operation == "toggle" || operation == "press" ? BotBrain::kFlip : -1;
                                if (request.count < 0) continue;
                            }
                            requests.push_back(std::move(request));
                        } else if (type == "clean") {
                            requests.push_back({Wish::Clean, action.value("scope", std::string("last")) == "all" ? "all" : "last"});
                        } else if (type == "recovery") {
                            requests.push_back({Wish::Recovery});
                        } else if (type == "quiet") {
                            requests.push_back({Wish::Quiet});
                        } else if (type == "cancel") {
                            requests.push_back({Wish::Cancel});
                        } else if (type == "repeat") {
                            requests.push_back({Wish::Repeat});
                        } else if (type == "who_here") {
                            requests.push_back({Wish::WhoIsHere});
                        } else if (type == "where") {
                            const std::string target = action.value("target", std::string());
                            if (Find(target)) requests.push_back({Wish::WhereIs, target});
                        } else if (type == "my_name") {
                            requests.push_back({Wish::MyName});
                        } else if (type == "menu") {
                            requests.push_back({Wish::Menu});
                        }
                        if (requests.size() >= 8) break;
                    }
                }
                if (requests.empty()) {
                    if (!inventionResult.empty()) {
                        const std::string done = "Spawned " + inventionResult + ".";
                        Speak(reply.empty() ? done : reply + " " + done);
                    } else if (actionRequired) {
                        Speak("I couldn't carry that out.");
                    } else {
                        Speak(reply.empty() ? "I do not know how to answer that yet." : reply);
                    }
                    return;
                }
                std::string spokenReply = reply;
                if (!inventionResult.empty()) {
                    const std::string done = "Spawned " + inventionResult + ".";
                    spokenReply = spokenReply.empty() ? done : spokenReply + " " + done;
                }
                Job job{std::move(requests), speakerName, heard.mine, std::move(spokenReply)};
                if (line.empty() && orders.empty() && Runtime::Now() >= nextRequest && !actionPreparing) QueueRun(job);
                else if (line.size() < kMostWaiting) line.push_back(std::move(job));
                else Speak("Please wait, the grill is full.");
            });
        }

        void Handle(const Speech::Heard& heard) {
            if (heard.requests.empty()) return;
            const Wish first = heard.requests.front().wish;
            const bool botEnabled = BotOn();
            const bool voiceControlEnabled = control && control->enabled.load();
            if (!botEnabled && !voiceControlEnabled) return;
            if (botEnabled && !voiceControlEnabled && heard.mine && !Options::botHearMe.On()) return;
            const bool rival = !heard.mine && Options::botBeef.On() && Rival(Speaker(heard));
            const bool overheard = heard.requests.front().target == BotBrain::kOverheard;
            if (rival || overheard) {
                const double now = Runtime::Now();
                if (!Options::botBeef.On() || now < nextBeef) return;
                nextBeef = now + kBeefGap;
                return Speak(BotTalk::Chat({rival ? Wish::Beef : first}));
            }
            {
                std::scoped_lock guard(textLock);
                lastHeard = heard.text;
            }
            Other* speaker = heard.mine ? nullptr : Speaker(heard);
            Runtime::Notify(Config::BotName(), (heard.mine ? "You" : speaker ? speaker->name : "Someone") + ": " + heard.text);
            if (first == Wish::Time && heard.requests.size() == 1) {
                ::Transform* head = HeadOf(speaker);
                if (!head) head = player->Head();
                return Speak(Reply(heard.requests.front(), heard, speaker, head));
            }
            const bool hasItemOrder = std::any_of(heard.requests.begin(), heard.requests.end(), ItemOrder);
            if (hasItemOrder) {
                std::vector<Request> localRequests;
                std::vector<Request> aiRequests;
                for (const Request& request : heard.requests) {
                    if (ItemOrder(request) || Automatic(request)) localRequests.push_back(request);
                    else if (AIConversation(request)) aiRequests.push_back(request);
                    else localRequests.push_back(request);
                }

                std::string prompt = AIText(aiRequests);
                if (prompt.empty()) {
                    localRequests.insert(localRequests.end(), aiRequests.begin(), aiRequests.end());
                    aiRequests.clear();
                }

                if (!localRequests.empty()) {
                    Job job{std::move(localRequests), speaker ? speaker->name : "", heard.mine, {}};
                    if (line.empty() && orders.empty() && Runtime::Now() >= nextRequest && !actionPreparing) QueueRun(job);
                    else if (line.size() < kMostWaiting) line.push_back(std::move(job));
                    else Speak("Please wait, the grill is full.");
                }

                if (!aiRequests.empty()) {
                    Speech::Heard conversation = heard;
                    conversation.requests = std::move(aiRequests);
                    conversation.text = std::move(prompt);
                    AskAI(conversation, speaker ? speaker->name : "");
                }
                return;
            }
            const bool modsOnly = std::all_of(heard.requests.begin(), heard.requests.end(), [](const Request& request) {
                return request.wish == Wish::Switch || request.wish == Wish::UnknownMod;
            });
            if (modsOnly) return TurnMods(heard);
            if (std::all_of(heard.requests.begin(), heard.requests.end(), Automatic)) {
                Job job{heard.requests, speaker ? speaker->name : "", heard.mine, {}};
                if (line.empty() && orders.empty() && Runtime::Now() >= nextRequest && !actionPreparing) QueueRun(job);
                else if (line.size() < kMostWaiting) line.push_back(std::move(job));
                else Speak("Please wait, the grill is full.");
                return;
            }
            AskAI(heard, speaker ? speaker->name : "");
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
            const bool canopyCards = order.id == BotBrain::kCanopyCardsBag;
            const bool vhsTapes = order.id == BotBrain::kVHSTapesBag;
            const bool bag = BotBrain::IsBag(order.id);
            const Giveaway::Kind kind = order.id == BotBrain::kMoneyBag ? Giveaway::Kind::Money : Giveaway::Kind::Giveaway;
            nextSpawn = now + (now < slowUntil ? kSlowGap : bag ? kBagGap : kSpawnGap);
            const bool styled = order.hue >= 0 || order.size != 0.0f;
            ::Component* item = canopyCards ? Giveaway::SpawnFilled(order.place, CanopyCardContents(), 35)
                              : vhsTapes ? Giveaway::SpawnFilled(order.place, order.contents)
                              : bag ? Giveaway::Spawn(order.place, order.gift, kind)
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
        try {
            if (!listening) return;
            for (const Speech::Heard& heard : Speech::Take()) Handle(heard);
            WatchNew();
            NextTurn();
            NextJob();
            SpawnNext();
            NextSpeech();
        } catch (const std::exception& error) {
            Drop();
            line.clear();
            Runtime::Notify(Config::BotName(), error.what());
        } catch (...) {
            Drop();
            line.clear();
            Runtime::Notify(Config::BotName(), "I stopped after an unexpected game error.");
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
