#include "Royale.hpp"
#include "Bundle.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Countdown.hpp"
#include "Fetch.hpp"
#include "Guard.hpp"
#include "HandMenu.hpp"
#include "Labels.hpp"
#include "MenuUsers.hpp"
#include "Motion.hpp"
#include "Online.hpp"
#include "Pace.hpp"
#include "RoyaleArmory.hpp"
#include "RoyaleBoard.hpp"
#include "RoyaleDrops.hpp"
#include "RoyaleEyes.hpp"
#include "RoyaleField.hpp"
#include "RoyaleFight.hpp"
#include "RoyalePeople.hpp"
#include "RoyaleShots.hpp"
#include "RoyaleTrip.hpp"
#include "RoyaleWire.hpp"
#include "Tutorial.hpp"

#include <android/log.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace BloodedVR::Royale {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Battle Royale";
        constexpr const char* kTag = "Blooded.AC";
        constexpr double kEarly = 8.0;

        enum class Phase { Loading, Waiting, Inside };

        struct Number {
            Vector3 place{0, 0, 0};
            std::string text;
            std::array<float, 3> colour{1.0f, 1.0f, 1.0f};
            double from = 0.0;
        };

        struct Round {
            explicit Round(const Match& next) : match(next), armory(match) {}

            Match match;
            Fetch fetch{"royale"};
            Fetch::Files files;
            std::unique_ptr<Kit> kit;
            Armory armory;
            std::unique_ptr<Field> field;
            std::unique_ptr<Trip> trip;
            std::unique_ptr<People> people;
            std::unique_ptr<Drops> drops;
            std::unique_ptr<Shots> shots;
            std::unique_ptr<Fight> fight;
            std::unique_ptr<Board> board;
            std::unique_ptr<Countdown> countdown;
            std::unique_ptr<Eyes> eyes;
            Piece confetti;
            Phase phase = Phase::Loading;
            Me me;
            std::optional<Ring> ring;
            int left = 0;
            int warned = -1;
            bool throne = false;
            bool told = false;
            bool horn = false;
            bool over = false;
            std::optional<Vector3> party;
            std::deque<Number> numbers;
            std::string home;
            double heard = Runtime::Now();
            double frame = Runtime::Now();
            double nextJump = 0.0;
            Pace pose;
        };

        std::unique_ptr<Round> now;
        Mod* toggle = nullptr;
        bool leaving = false;
        int skipped = 0;
        double pressed = 0.0;

        bool Supported() {
            static const bool supported = Bundle::Supported() && Armory::Supported() && Trip::Supported();
            return supported;
        }

        double Time(const Round& round) { return Runtime::Now() - round.match.start; }

        bool Sits(const Match& match) { return match.mine && !Options::royalePlay.On(); }

        bool Watches(const Round& round) { return round.throne || round.me.state == State::Out; }

        void Turn(bool on) {
            Runtime::Post([on] {
                leaving = true;
                Runtime::SetEnabled(*toggle, on, false);
                leaving = false;
            });
        }

        void Close() {
            if (!now) return;
            const std::unique_ptr<Round> round = std::move(now);
            skipped = round->match.id;
            Online::SetHurry(false);
            if (round->match.mine) Turn(false);
            if (round->phase != Phase::Inside) return;
            round->trip->Home();
            round->eyes.reset();
            Guard::SetMatch(false);
        }

        void Fail(const std::string& reason) {
            __android_log_print(ANDROID_LOG_WARN, kTag, "royale: stopped, %s", reason.c_str());
            Runtime::Notify(kTitle, reason);
            RoyaleWire::Leave();
            Close();
        }

        template <typename Work>
        void Safely(Work work) {
            std::string reason = "Stopped after an error";
            try {
                return work();
            } catch (const std::exception& error) {
                reason = error.what();
            } catch (...) {
            }
            Fail(reason);
        }

        void Join(Round& round) {
            NetPlayer* me = NetPlayer::Local();
            round.throne = Sits(round.match);
            RoyaleWire::Ready(me ? me->DisplayName() : "", round.throne, [id = round.match.id](bool worked, const std::string& problem) {
                if (worked) return;
                Runtime::Post([id, problem] {
                    if (now && now->match.id == id) Fail(problem);
                });
            });
        }

        void Take(const Match& match) {
            if (!match.id) {
                if (now) Close();
                skipped = 0;
                return;
            }
            if (now && now->match.id == match.id) {
                now->match.start = match.start;
                now->heard = Runtime::Now();
                if (now->phase != Phase::Loading) Join(*now);
                return;
            }
            if (match.id == skipped || (!Options::watchEvents.On() && !match.mine) || Tutorial::Running()) return;
            if (now) Close();
            if (!Supported() || match.weapons.empty() || match.ranks.empty()) return Runtime::Notify(kTitle, "This game version can't show it");
            now = std::make_unique<Round>(match);
            Online::SetHurry(true);
            const double left = -Time(*now);
            __android_log_print(ANDROID_LOG_INFO, kTag, "royale: match %d, %s, %s, %.1f s to go", match.id, match.mine ? "mine" : "from the owner", match.everywhere ? "every room" : "this room", left);
            if (left > Countdown::kShortest) now->countdown = std::make_unique<Countdown>(kTitle, left);
            if (match.mine && !toggle->enabled) Turn(true);
            const std::string wait = "Starts in " + std::to_string(std::max(static_cast<int>(std::lround(left)), 0)) + " seconds, ";
            Runtime::Notify(kTitle, wait + (match.mine ? Sits(match) ? "you watch from the throne" : "you play too" : "put your items away. Not now? Press Sit Out in Room"));
        }

        void Load(Round& round) {
            if (!round.kit) {
                if (round.fetch.Downloading() && !round.told) {
                    round.told = true;
                    Runtime::Notify(kTitle, "Getting the map, this happens only once");
                }
                if (round.fetch.Done(round.files)) round.kit = std::make_unique<Kit>(round.files.scenery);
                return;
            }
            if (!round.kit->Load() || !round.armory.Step()) return;
            if (!round.field) {
                round.field = std::make_unique<Field>(*round.kit, round.match.spot);
                round.trip = std::make_unique<Trip>(round.match, *round.field);
                round.people = std::make_unique<People>(*round.kit, round.armory, round.match);
                round.drops = std::make_unique<Drops>(*round.kit, round.armory, round.match.spot);
                round.shots = std::make_unique<Shots>(*round.kit, round.armory, round.match);
                round.fight = std::make_unique<Fight>(*round.kit, round.armory, *round.field, *round.drops, *round.shots, round.match);
                round.board = std::make_unique<Board>(*round.kit);
                return;
            }
            if (!round.field->Warm()) return;
            round.phase = Phase::Waiting;
            __android_log_print(ANDROID_LOG_INFO, kTag, "royale: map ready at %.1f s", Time(round));
            Join(round);
        }

        std::string NameOf(const Round& round, int number) { return number == round.me.number ? "You" : round.people->Name(number); }

        std::string Left(int left) { return left == 1 ? "1 monkey left" : std::to_string(left) + " monkeys left"; }

        void Cheer(Round& round, Vector3 place) {
            round.party = place;
            round.kit->Play("win", place);
        }

        void Take(Round& round, const Me& me) {
            const Me old = std::exchange(round.me, me);
            const Vector3 head = player->Head()->GetPosition();
            round.fight->Take(me);
            if (me.hurt > 0) {
                if (const std::optional<Vector3> from = round.people->Head(me.by)) round.board->Hurt(*from - head);
                round.kit->Play("hurt", head, 0.9f);
                for (const bool left : {true, false}) Scene::Vibrate(left, 0.5f, 0.12f);
            }
            if (me.jelly > 0) {
                round.kit->Play("jelly", head, 0.8f);
                for (const bool left : {true, false}) Scene::Vibrate(left, 0.25f, 0.1f);
            }
            if (me.got) {
                const Held got{me.got->first, me.got->second};
                const Color colour = got.weapon == kShieldItem ? Color(0.45f, 0.72f, 1.0f, 1.0f) : got.weapon == kHealthItem ? Color(0.5f, 0.95f, 0.55f, 1.0f) : RankColour(round.match, got.rank);
                round.kit->Play(got.weapon >= kShieldItem ? "heal" : "pickup", head, 0.9f);
                round.board->Say(round.fight->Title(got), got.weapon >= kShieldItem ? "+50" : "", {colour.r, colour.g, colour.b, 1.0f}, 1.6);
                for (const bool left : {true, false}) Scene::Vibrate(left, 0.35f, 0.08f);
            }
            if (me.state == State::Out && old.number && old.state != State::Out) {
                round.kit->Play("out", head);
                round.board->Say("You are out", me.place > 0 ? "Place " + std::to_string(me.place) + ", watch the rest from above" : "Watch the rest from above", Board::kBad, 4.0);
            }
        }

        void Take(Round& round, const Fall& fall) {
            round.left = fall.left;
            const bool mine = fall.number == round.me.number;
            const std::string name = NameOf(round, fall.number);
            const std::string by = fall.by ? NameOf(round, fall.by) : "";
            const std::optional<Vector3> head = mine ? std::nullopt : round.people->Head(fall.number);
            std::string line = name;
            if (!by.empty()) line = by + " got " + (mine ? "you" : name);
            else if (fall.cause == kJelly) line += " melted in the jelly";
            else if (fall.cause == kFell) line += " fell off the map";
            else if (fall.cause == kLeft) line += " left";
            round.board->Feed(line, fall.by == round.me.number ? Board::kGold : mine ? Board::kBad : Board::kWhite);
            if (head) {
                round.shots->Puff(*head, 0.9f, {1.0f, 0.95f, 0.85f, 0.9f}, 0.6f);
                round.kit->Play("poof", *head);
            }
            round.people->Gone(fall.number);
            if (fall.by == round.me.number && !mine) round.board->Say("You got " + name + "!", Left(fall.left), Board::kGold, 2.4);
        }

        void Take(Round& round, const Did& did) {
            constexpr std::size_t kMost = 12;
            const std::optional<Vector3> head = round.people->Head(did.number);
            round.kit->Play(did.out ? "knock" : did.head ? "headshot" : "hit", player->Head()->GetPosition(), 0.8f);
            if (!head) return;
            const std::array<float, 3> colour = did.blocked ? std::array{0.45f, 0.75f, 1.0f} : did.head ? std::array{1.0f, 0.82f, 0.35f} : std::array{1.0f, 1.0f, 1.0f};
            round.numbers.push_back({*head, std::to_string(did.hurt), colour, Runtime::Now()});
            while (round.numbers.size() > kMost) round.numbers.pop_front();
        }

        void Take(Round& round, const Loot& loot) {
            std::optional<Vector3> from;
            if (loot.chest >= 0) {
                from = round.field->ChestSpot(loot.chest);
                round.field->Open(loot.chest, false);
                round.kit->Play("chest", round.match.spot + *from);
            }
            round.drops->Add(loot, from);
        }

        void Take(Round& round, const Ring& ring) {
            const bool fresh = round.ring && round.ring->number != ring.number;
            round.ring = ring;
            if (!fresh) return;
            round.board->Say("New safe zone", "Look at the map on your hand", Board::kCalm, 3.0);
            round.kit->Play("ring", player->Head()->GetPosition(), 0.7f);
        }

        void Take(Round& round, const Ending& ending) {
            round.over = true;
            const bool mine = ending.number && ending.number == round.me.number;
            const Vector3 head = player->Head()->GetPosition();
            const std::string small = std::to_string(ending.kills) + (ending.kills == 1 ? " monkey" : " monkeys") + " out";
            round.board->Say(!ending.number ? "Nobody wins" : mine ? "You win!" : ending.name + " wins!", ending.number ? small : "", Board::kGold, 9.0);
            const std::optional<Vector3> winner = mine ? std::optional(head) : round.people->Head(ending.number);
            if (winner) Cheer(round, *winner);
            else round.kit->Play("win", head);
        }

        void Take(Round& round, const News& news) {
            round.heard = Runtime::Now();
            if (!round.field) return;
            std::visit([&round](const auto& message) {
                using Kind = std::decay_t<decltype(message)>;
                if constexpr (std::is_same_v<Kind, Crowd>) round.people->Take(message, round.me.number);
                else if constexpr (std::is_same_v<Kind, Moment>) {
                    round.left = message.left;
                    round.people->Take(message);
                } else if constexpr (std::is_same_v<Kind, Opened>) {
                    for (const int chest : message.chests) round.field->Open(chest, true);
                } else if constexpr (std::is_same_v<Kind, Gone>) round.drops->Take(message.drop);
                else if constexpr (!std::is_same_v<Kind, Match>) Take(round, message);
            }, news);
        }

        void Listen() {
            for (const News& news : RoyaleWire::Drain()) {
                if (const auto* match = std::get_if<Match>(&news)) Take(*match);
                else if (now) Take(*now, news);
            }
        }

        void ShowField(Round& round, float seconds) {
            const double time = Time(round);
            const Vector3 head = player->Head()->GetPosition();
            const Vector3 look = Angles(player->Head()->GetRotation());
            Field::View view;
            view.eye = head;
            view.island = round.trip->Island(time);
            view.time = static_cast<float>(time);
            view.seconds = seconds;
            view.bus = round.trip->Bus(time);
            view.rides = round.trip->Rides();
            view.throne = round.throne ? round.trip->Throne() : round.people->Seated();
            view.stand = round.trip->Stand();
            if (round.ring) {
                view.ring = RingAt(*round.ring, Runtime::Now());
                view.next = round.ring->to;
            }
            view.me = head - view.island;
            view.yaw = look.y;
            round.field->Frame(view);
        }

        void Enter(Round& round) {
            round.home = MenuUsers::RoomKey();
            Guard::SetMatch(true);
            round.eyes = std::make_unique<Eyes>();
            round.phase = Phase::Inside;
            ShowField(round, 0.0f);
            round.trip->Enter(round.me.number, round.throne);
        }

        void Wait(Round& round) {
            if (round.throne != Sits(round.match) && Time(round) < -kEarly) Join(round);
            if (!round.me.number || Time(round) < -kEarly || !player || !player->Alive() || player->Held()) return;
            Enter(round);
        }

        void SendPose(Round& round) {
            constexpr double kGap = 0.2;
            const State state = round.me.state;
            const bool rides = state == State::Riding;
            const bool agreed = state == State::Throne || rides != round.trip->Jumped();
            if (!round.me.number || state == State::Out || !agreed || !round.pose.Due(kGap)) return;
            ::Transform* head = player->Head();
            const Vector3 look = Angles(head->GetRotation());
            const Quaternion level = Undo(Scene::Euler(0.0f, look.y, 0.0f));
            const auto hand = [&](bool left) { return Vector3::ClampMagnitude(Scene::Turn(level, Hand(left)->GetPosition() - head->GetPosition()), 1.5f); };
            Stance stance;
            stance.head = head->GetPosition() - round.match.spot;
            if (rides) {
                const std::optional<Pose> bus = round.trip->Bus(Time(round));
                stance.head = Scene::Turn(Undo(bus->rotation), head->GetPosition() - bus->position);
            }
            stance.yaw = look.y;
            stance.pitch = look.x;
            stance.left = hand(true);
            stance.right = hand(false);
            round.fight->Fill(stance);
            if (rides) stance.flags |= kRiding;
            if (round.trip->Glides()) stance.flags |= kGliding;
            if (const std::optional<Pose> throne = round.trip->Throne()) stance.gun = {0.0f, Yaw(Scene::Turn(throne->rotation, {0.0f, 0.0f, 1.0f})), 0.0f};
            RoyaleWire::Pose(stance.Pack());
        }

        void Travel(Round& round) {
            constexpr double kAgain = 0.5;
            const double time = Time(round);
            const std::optional<Trip::Event> event = round.trip->Tick(time, round.me.state, round.ring);
            if (event == Trip::Event::Jumped) round.board->Say("Look where you want to go", "Look down to dive, your left stick steers", Board::kCalm, 4.0);
            if (event == Trip::Event::Landed) {
                const Vector3 place = BodyPosition() - round.match.spot;
                const std::string name = round.field->Name(place);
                round.kit->Play("land", BodyPosition());
                round.board->Say(name.empty() ? "You made it" : name, "Open a chest to get a better gun", Board::kGood, 3.2);
            }
            if (round.me.state != State::Riding || !round.trip->Jumped() || Runtime::Now() < round.nextJump) return;
            round.nextJump = Runtime::Now() + kAgain;
            RoyaleWire::Jump();
        }

        void Warn(Round& round) {
            if (!round.ring || round.over || Runtime::Now() < round.ring->begin + round.ring->wait || round.warned == round.ring->number) return;
            round.warned = round.ring->number;
            round.board->Say("The jelly is closing in", Watches(round) ? "" : "Get inside the white circle", Board::kJam, 3.0);
            round.kit->Play("warning", player->Head()->GetPosition(), 0.8f);
        }

        void DrawNames(const Round& round) {
            constexpr std::size_t kMost = 14;
            constexpr float kGrow = 0.032f;
            constexpr float kAbove = 1.05f;
            if (!Watches(round)) return;
            const Vector3 eye = player->Head()->GetPosition();
            std::vector<People::Note> notes = round.people->Notes();
            std::erase_if(notes, [](const People::Note& note) { return note.state != State::Playing; });
            std::sort(notes.begin(), notes.end(), [eye](const auto& left, const auto& right) { return Vector3::Distance(left.head, eye) < Vector3::Distance(right.head, eye); });
            if (notes.size() > kMost) notes.resize(kMost);
            for (const People::Note& note : notes) {
                const float size = std::max(Vector3::Distance(note.head, eye) * kGrow, 0.12f);
                const std::string text = note.name + "  " + std::to_string(note.body.health + note.body.shield);
                Labels::Draw(0x5000u + static_cast<std::uintptr_t>(note.number), text, note.head + kUp * (kAbove + size), size, {1.0f, 1.0f, 1.0f});
            }
        }

        void DrawNumbers(Round& round) {
            constexpr double kStay = 0.9;
            constexpr float kRise = 0.55f;
            constexpr float kAbove = 0.35f;
            constexpr float kGrow = 0.045f;
            const double clock = Runtime::Now();
            const Vector3 eye = player->Head()->GetPosition();
            std::erase_if(round.numbers, [clock](const Number& number) { return clock - number.from > kStay; });
            std::uintptr_t key = 0x4000u;
            for (const Number& number : round.numbers) {
                const auto age = static_cast<float>((clock - number.from) / kStay);
                const float size = std::max(Vector3::Distance(number.place, eye) * kGrow, 0.12f) * (1.0f - age * age * 0.6f);
                Labels::Draw(key++, number.text, number.place + kUp * (kAbove + kRise * age + size * 0.5f), size, number.colour);
            }
        }

        bool Lost(Round& round) {
            constexpr double kSilence = 12.0;
            constexpr double kBegun = 5.0;
            if (round.me.number && Time(round) > kBegun && Runtime::Now() - round.heard > kSilence) {
                Fail("Lost the menu server, so you are back");
                return true;
            }
            if (round.phase == Phase::Inside && MenuUsers::RoomKey() != round.home) {
                RoyaleWire::Leave();
                Close();
                return true;
            }
            return false;
        }

        void Step() {
            Listen();
            if (!now) return;
            Round& round = *now;
            if (!Options::watchEvents.On() && !round.match.mine) {
                RoyaleWire::Leave();
                return Close();
            }
            if (Lost(round)) return;
            if (round.phase == Phase::Loading) return Load(round);
            if (round.phase == Phase::Waiting) return Wait(round);
            round.eyes->Keep();
            Travel(round);
            const bool able = round.me.state == State::Playing && round.trip->Jumped() && !round.over;
            round.fight->Tick(round.people->Targets(), able);
            round.shots->Send();
            Warn(round);
            DrawNames(round);
            DrawNumbers(round);
            SendPose(round);
        }

        std::string Clock(const Round& round, bool& hot) {
            if (!round.ring || round.over) return "";
            const auto text = [](double seconds) {
                const int whole = std::max(static_cast<int>(std::ceil(seconds)), 0);
                return std::to_string(whole / 60) + (whole % 60 < 10 ? ":0" : ":") + std::to_string(whole % 60);
            };
            const double moves = round.ring->begin + round.ring->wait - Runtime::Now();
            if (moves > 0.0) return "Jelly moves in " + text(moves);
            hot = true;
            const double rest = moves + round.ring->shrink;
            return rest > 0.0 ? "Jelly is closing " + text(rest) : "";
        }

        bool LooksAtHand(Vector3 head, Vector3 look, Vector3 palm) {
            constexpr float kLow = -0.34f;
            constexpr float kInView = 0.74f;
            const Vector3 way = palm - head;
            return !HandMenu::IsOpen() && way.y > kLow && Vector3::Dot(Vector3::Normalize(way), look) > kInView;
        }

        void ShowBoard(Round& round, float seconds) {
            const double time = Time(round);
            ::Transform* head = player->Head();
            const Vector3 eye = head->GetPosition();
            const Vector3 place = eye - round.trip->Island(time);
            const bool menuLeft = !Options::rightHanded.On();
            Board::View view;
            round.fight->Fill(view);
            view.head = eye;
            view.look = head->GetRotation();
            view.seconds = seconds;
            view.playing = round.me.state == State::Playing && !round.over;
            view.left = time > 0.0 ? round.left : 0;
            view.clock = Clock(round, view.hot);
            if (!view.playing) view.hint.clear();
            if (round.trip->DoorsOpen(time)) view.hint = "Jump out the back, or squeeze both triggers";
            else if (view.playing && round.trip->Falls()) view.hint.clear();
            const float outside = round.ring && view.playing ? Outside(RingAt(*round.ring, Runtime::Now()), place) : -1.0f;
            view.jelly = outside > 1.0f;
            if (view.jelly && view.hint.empty()) view.hint = "Jelly! Run " + std::to_string(static_cast<int>(std::ceil(outside))) + " m to the white circle";
            view.palm = Hand(menuLeft)->GetPosition();
            view.map = LooksAtHand(eye, head->GetForward(), view.palm);
            view.where = round.field->Name(place);
            if (time < round.match.ride) view.path = round.match.bus;
            if (Watches(round)) {
                for (const People::Note& note : round.people->Notes()) {
                    if (note.state != State::Playing) continue;
                    const Vector3 at = note.head - round.match.spot;
                    view.dots.push_back({at.x, at.z, Board::kGold});
                }
            }
            round.board->Frame(view);
        }

        void Hums(Round& round) {
            constexpr float kHeard = 170.0f;
            const double time = Time(round);
            const Vector3 head = player->Head()->GetPosition();
            const std::optional<Pose> bus = round.trip->Bus(time);
            const bool near = bus && Vector3::Distance(bus->position, head) < kHeard;
            round.kit->Hum("busloop", bus ? bus->position : head, near ? round.trip->Rides() ? 0.45f : 0.8f : 0.0f);
            const float wind = round.trip->Falls() ? std::clamp(Velocity().magnitude() / 16.0f, 0.0f, 1.0f) * 0.6f : 0.0f;
            round.kit->Hum("windloop", head, wind);
            if (round.horn || time < 0.0) return;
            round.horn = true;
            if (near) round.kit->Play("horn", bus->position);
        }

        void Party(Round& round) {
            if (!round.party) return;
            if (!round.confetti.Alive()) round.kit->Copy(round.confetti, "confetti");
            round.confetti.Show(true);
            round.confetti.Put(*round.party, {0.0f, 0.0f, 0.0f, 1.0f});
        }

        void Draw(Round& round) {
            const double clock = Runtime::Now();
            const auto seconds = static_cast<float>(std::clamp(clock - round.frame, 0.0, 0.1));
            round.frame = clock;
            if (round.countdown) {
                const double left = -Time(round);
                if (left < -Countdown::kStay) round.countdown.reset();
                else round.countdown->Draw(left, player->Head()->GetPosition(), player->Head()->GetForward(), seconds);
            }
            if (round.phase != Phase::Inside) return;
            ShowField(round, seconds);
            const Vector3 eye = player->Head()->GetPosition();
            const double time = Time(round);
            const Vector3 island = round.trip->Island(time);
            round.people->Frame({eye, island, round.trip->Bus(time), Watches(round)});
            for (const People::Fired& shot : round.people->Shots()) round.shots->Show(shot, eye);
            round.shots->Frame(seconds, eye, round.people->Targets());
            round.drops->Frame(island, eye, static_cast<float>(time), seconds);
            round.fight->Frame(seconds, round.me.state == State::Playing && round.trip->Jumped() && !round.over);
            Hums(round);
            Party(round);
            ShowBoard(round, seconds);
        }

        bool Here() {
            const auto alive = [](auto* object) { return object && object->Alive(); };
            return alive(player) && alive(player->Head()) && alive(player->Body()) && alive(player->Rigid());
        }

        void Answer(bool worked, const std::string& problem) {
            if (worked) return;
            Runtime::Notify(kTitle, problem);
            Turn(false);
        }

        void Ask() {
            if (leaving) return;
            pressed = Runtime::Now();
            if (Online::Role() != Online::kOwner) return Answer(false, "Only the owner can start this");
            skipped = 0;
            RoyaleWire::Start(Options::eventScope.Int() == 1, [](bool worked, const std::string& problem) { Answer(worked, problem); });
        }

        void Watch() {
            constexpr double kAnswerWait = 20.0;
            if (!now && Runtime::Now() - pressed > kAnswerWait) Turn(false);
        }

        void Stop() {
            if (!leaving) RoyaleWire::Stop([](bool, const std::string&) {});
        }

        void SitOut() {
            if (!now) return;
            RoyaleWire::Leave();
            Close();
            Runtime::Notify(kTitle, "You sit this one out");
        }
    }

    bool Inside() { return now && now->phase == Phase::Inside; }

    void Tick() {
        if (Here()) Safely(Step);
    }

    void Frame() {
        if (now && Here()) Safely([] { Draw(*now); });
    }

    void Register() {
        toggle = &Registry::AddToggle(Category::kRoom, "Battle Royale", "A giant map in the void with chests, real guns and the blooded bus, Events Are For picks who plays", Watch, Ask, Stop);
        toggle->supported = Supported;
        toggle->shown = [] { return Online::Role() == Online::kOwner; };
        toggle->remembered = false;
        toggle->always = true;
        toggle->spared = true;
        Mod& out = Registry::AddButton(Category::kRoom, "Sit Out", "Leaves the battle royale and brings you back to where you were", SitOut);
        out.shown = [] { return now && !now->match.mine; };
        out.always = true;
    }
}
