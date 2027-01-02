#include "Concert.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Countdown.hpp"
#include "Fetch.hpp"
#include "Hook.hpp"
#include "MapHide.hpp"
#include "MenuUsers.hpp"
#include "Message.hpp"
#include "Mods.hpp"
#include "Motion.hpp"
#include "Online.hpp"
#include "Scene.hpp"
#include "Sound.hpp"
#include "Stage.hpp"
#include "WordBoard.hpp"

#include <android/log.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace BloodedVR::Concert {
    using namespace Game;

    namespace {
        constexpr const char* kTag = "Blooded.AC";
        constexpr double kVoiceDelay = 0.2;
        constexpr double kOwnerGone = 10.0;
        constexpr double kWarmUp = 0.7;
        constexpr float kOnIce = 1.4f;

        struct Event {
            const char* title;
            const char* name;
            std::vector<std::string> song;
            const char* missing;
            double tooLate;
            float stride;
            const char* about;
            Mod* toggle = nullptr;
        };

        Event events[] = {
            {"Titanic Concert", "titanic", {"juice", "titanic"}, "Put the song in Blooded.AC/Sounds, its name needs Juice and Titanic", 165.0, 8.0f, "Starts the Titanic concert, Events Are For picks who sees it. Turn it off to stop it"},
            {"Travis Concert", "travis", {"travis", "concert"}, nullptr, 180.0, 8.0f, "A 40 meter tall Travis dances over everyone, Events Are For picks who sees it. Turn it off to stop it"},
            {"Stickman Fight", "fight", {"stickman", "fight"}, nullptr, 285.0, 4.0f, "Boreal and Cinder fight with ice and lava for 5 minutes, Events Are For picks who sees it. Turn it off to stop it"},
            {"Blooded.AC Lore", "lore", {"BloodedVR", "lore"}, nullptr, 235.0, 2.0f, "The story of BloodedVR and this menu, told by Blood Bot, Events Are For picks who sees it. Turn it off to stop it"},
        };

        struct Rider {
            Ref<NetPlayer> player;
            Vector3 ice;
            bool here = false;
        };

        struct Running {
            Event& event;
            Online::Show show;
            Fetch fetch;
            Fetch::Files files;
            std::unique_ptr<Stage> stage;
            std::unique_ptr<WordBoard> words;
            std::unique_ptr<Countdown> countdown;
            double counted = 0.0;
            MapHide map;
            std::string song;
            bool fetched = false;
            bool singing = false;
            bool sung = false;
            bool busy = false;
            bool hushed = false;
            double doubt = 0.0;
            double delay = kVoiceDelay;
            double asked = 0.0;
            int asks = 0;
            bool moved = false;
            double began = Runtime::Now();
            double frame = began;
            double ownerSeen = began;
            double warm = 0.0;
            bool told = false;
            bool looked = false;
            bool visible = false;
            bool ending = false;
            float flash = 0.0f;
            float light = 0.0f;
            std::size_t buzz = 0;
            bool placed = false;
            Vector3 centre;
            float floor = 0.0f;
            float eyes = 1.5f;
            Pace look;
            std::array<Rider, Stage::kFloes> riders;

            Running(Event& event, const Online::Show& show) : event(event), show(show), fetch(show.name) {}
        };

        std::unique_ptr<Running> now;
        bool leaving = false;
        std::optional<bool> guarded;
        int finished = 0;
        double pressed = 0.0;
        Event* asked = nullptr;
        double framed = 0.0;
        void (*oldFrame)(void*, void*) = nullptr;

        double Time(const Running& run) { return Runtime::Now() - run.show.start - run.delay; }

        bool Here() {
            const auto alive = [](auto* object) { return object && object->Alive(); };
            return alive(player) && alive(player->Head());
        }

        std::string Song(const Event& event) {
            const auto has = [](const std::string& name, const std::string& word) {
                const auto same = [](unsigned char left, unsigned char right) { return std::tolower(left) == right; };
                return std::search(name.begin(), name.end(), word.begin(), word.end(), same) != name.end();
            };
            const std::vector<std::string> names = SoundBoard::Names();
            const auto found = std::find_if(names.begin(), names.end(), [&](const std::string& name) {
                return std::all_of(event.song.begin(), event.song.end(), [&](const std::string& word) { return has(name, word); });
            });
            return found == names.end() ? "" : *found;
        }

        void Turn(Event& event, bool on) {
            Runtime::Post([&event, on] {
                leaving = true;
                Runtime::SetEnabled(*event.toggle, on, false);
                leaving = false;
            });
        }

        void StopForAll() { Online::StopShow([](bool, const std::string&) {}); }

        void Forget() {
            if (!now) return;
            Online::SetMusic(false);
            if (Options::watchEvents.On() && !now->moved) finished = now->show.id;
            if (now->sung && SoundBoard::Playing(now->song)) SoundBoard::Stop();
            if (now->show.mine && (pressed <= now->began || asked != &now->event)) Turn(now->event, false);
            now.reset();
        }

        void Fail(const std::string& reason) {
            __android_log_print(ANDROID_LOG_WARN, kTag, "concert: stopped, %s", reason.c_str());
            Runtime::Notify(now ? now->event.title : "Event", reason);
            if (now && now->show.mine && !now->show.everywhere) StopForAll();
            Forget();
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

        void Start(Event& event, const Online::Show& show) {
            now = std::make_unique<Running>(event, show);
            now->song = Song(event);
            if (show.mine) {
                now->delay = 0.0;
                if (!event.toggle->enabled) Turn(event, true);
            }
            const double left = -Time(*now);
            __android_log_print(ANDROID_LOG_INFO, kTag, "concert: %s, %s, %s, %.1f s to go", event.name, show.mine ? "mine" : "from the owner", show.everywhere ? "every room" : "this room", left);
            if (left > Countdown::kShortest) now->countdown = std::make_unique<Countdown>(event.title, left);
            const std::string wait = "Starts in " + std::to_string(static_cast<int>(std::lround(left))) + " seconds";
            const std::string where = show.everywhere ? " for every menu user" : show.mine ? "" : ", stay close to the owner to hear it";
            Runtime::Notify(event.title, left < 1.0 ? "Already running, you join in a moment" : wait + where);
        }

        void End(Running& run, const std::string& reason, bool stop) {
            if (run.ending) return;
            run.ending = true;
            if (stop && run.show.mine) StopForAll();
            if (!reason.empty()) Runtime::Notify(run.event.title, reason);
        }

        void Protect() {
            const bool wanted = Options::protectEvents.On();
            if (!now || !now->show.mine || now->ending || guarded == wanted) return;
            guarded = wanted;
            Online::ProtectShow(wanted, [](bool worked, const std::string& problem) {
                if (!worked) Runtime::Notify("Protect My Events", problem);
            });
        }

        void Listen() {
            const std::optional<Online::Show> live = Online::CurrentShow();
            if (now) {
                Online::Show& show = now->show;
                if (!live && show.everywhere && Online::MyRoom() != show.room) {
                    now->moved = true;
                    End(*now, "", false);
                } else if (!live || live->id != show.id) {
                    End(*now, "The event was stopped", false);
                } else {
                    show.start = live->start;
                    if (live->placed && !show.placed) show = *live;
                }
                if (!Options::watchEvents.On()) End(*now, "", !show.everywhere);
                return;
            }
            if (!live || live->id == finished || !Options::watchEvents.On()) return;
            const auto event = std::find_if(std::begin(events), std::end(events), [&](const Event& entry) { return live->name == entry.name; });
            if (event == std::end(events)) return;
            if (Runtime::Now() - live->start > event->tooLate) finished = live->id;
            else Start(*event, *live);
        }

        void WatchOwner(Running& run) {
            const double time = Runtime::Now();
            if (run.show.mine || run.show.everywhere || !Online::Connected() || Online::Room().contains(run.show.by)) run.ownerSeen = time;
            else if (time - run.ownerSeen > kOwnerGone) End(run, "The owner left, so the event is over", false);
        }

        void Aim(Online::Show& show) {
            const Vector3 place = player->Head()->GetPosition();
            const Vector3 ahead = Flat(player->Head()->GetForward());
            show.x = place.x;
            show.y = place.y;
            show.z = place.z;
            show.yaw = std::atan2(ahead.x, ahead.z) * 57.29578f;
        }

        void Settle(Running& run) {
            constexpr double kEarly = 6.0;
            constexpr double kAgain = 3.0;
            constexpr int kTries = 3;
            const std::optional<Online::Show> live = Online::CurrentShow();
            if (!run.show.everywhere || !live || live->placed || Time(run) < -kEarly || Runtime::Now() - run.asked < kAgain) return;
            run.asked = Runtime::Now();
            Online::Show spot = run.show;
            if (!spot.placed) Aim(spot);
            Online::PlaceShow(spot);
            if (++run.asks < kTries) return;
            spot.placed = true;
            run.show = spot;
        }

        bool Chosen(const Running& run) {
            constexpr float kNear = 10.0f;
            constexpr float kFar = 15.0f;
            const std::uint32_t me = Online::Me();
            const float reach = run.singing ? kNear : kFar;
            std::map<std::uint32_t, Vector3> heads = MenuUsers::Heads();
            heads[me] = player->Head()->GetPosition();
            const std::map<std::uint32_t, int> roles = Online::Room();
            const auto place = [&](std::uint32_t id) {
                const auto role = roles.find(id);
                const bool owner = id == me ? Online::Role() == Online::kOwner : role != roles.end() && role->second == Online::kOwner;
                return std::pair(!owner, id);
            };
            const std::set<std::uint32_t> wanting = Online::Music();
            std::vector<std::uint32_t> order(wanting.begin(), wanting.end());
            std::sort(order.begin(), order.end(), [&](std::uint32_t left, std::uint32_t right) { return place(left) < place(right); });
            std::vector<Vector3> singers;
            for (const std::uint32_t id : order) {
                const auto head = heads.find(id);
                if (head == heads.end() || place(id) >= place(me)) continue;
                if (std::none_of(singers.begin(), singers.end(), [&](const Vector3& other) { return Vector3::Distance(other, head->second) < reach; })) singers.push_back(head->second);
            }
            return std::none_of(singers.begin(), singers.end(), [&](const Vector3& other) { return Vector3::Distance(other, heads[me]) < reach; });
        }

        void Sing(Running& run) {
            constexpr double kSure = 1.5;
            const bool able = run.fetched && !run.song.empty() && Options::eventMusic.On() && !run.hushed && !run.ending;
            const double time = Runtime::Now();
            Online::SetMusic(able);
            const bool wanted = able && Chosen(run);
            if (wanted == run.singing) run.doubt = time;
            else if (!able || time - run.doubt > kSure) {
                run.singing = wanted;
                __android_log_print(ANDROID_LOG_INFO, kTag, "concert: %s", wanted ? ("my mic plays " + std::filesystem::path(run.song).filename().string()).c_str() : "another mic plays the music");
            }
            if (run.song.empty()) return;
            if (SoundBoard::Playing(run.song)) {
                run.busy = false;
                if (run.singing || !run.sung) return;
                run.sung = false;
                SoundBoard::Stop();
                return;
            }
            if (!run.singing) return;
            if (!SoundBoard::FreeFor(run.song)) run.busy = true;
            else if (run.sung && !run.busy) run.hushed = true;
            else {
                run.sung = true;
                run.busy = false;
                SoundBoard::PlayAt(run.song, run.show.start);
            }
        }

        void Prepare(Running& run) {
            if (!run.stage) {
                if (run.fetch.Downloading() && !run.told) {
                    run.told = true;
                    Runtime::Notify(run.event.title, "Getting the scenery, this happens only once");
                }
                if (!run.fetch.Done(run.files)) return;
                std::filesystem::path song;
                const Fetch::SoundState sound = run.fetch.Sound(song);
                if (sound == Fetch::SoundState::Waiting) return;
                run.fetched = true;
                if (run.song.empty() && sound == Fetch::SoundState::Ready) run.song = song.string();
                const bool sings = !run.song.empty() && Options::eventMusic.On();
                Runtime::Notify(run.event.title, sings ? "Your mic plays the music. Turn that or events off in Online" : "Not now? Turn off Watch The Owner's Events in Online");
                run.stage = std::make_unique<Stage>(run.files.scenery);
                run.map.Look();
                return;
            }
            if (run.warm > 0.0 || !run.stage->Load()) return;
            run.warm = Runtime::Now() + kWarmUp;
            if (!run.files.words.empty()) run.words = std::make_unique<WordBoard>(run.files.words, run.stage->Times().wordsWidth);
            run.stage->Wake();
            __android_log_print(ANDROID_LOG_INFO, kTag, "concert: scenery ready at %.1f s", Time(run));
        }

        void Follow(Running& run, float seconds) {
            constexpr float kDeepest = 8.0f;
            constexpr float kTall = 1.5f;
            constexpr float kJump = 3.0f;
            constexpr float kEase = 4.0f;
            constexpr double kSlide = 0.1;
            const double late = run.singing ? 0.0 : kVoiceDelay;
            run.delay = run.visible ? run.delay + std::clamp(late - run.delay, -kSlide * seconds, kSlide * seconds) : late;
            const Vector3 head = player->Head()->GetPosition();
            RaycastHit hit;
            if (run.look.Due(0.1) && FindWall(head, kDown, hit, kDeepest)) run.floor = hit.point.y;
            else if (!run.placed) run.floor = head.y - kTall;
            if (!run.placed) {
                run.placed = run.show.placed;
                run.centre = {run.show.x, run.floor, run.show.z};
                run.eyes = std::clamp(head.y - run.floor, 0.6f, 2.0f);
            }
            const float climb = run.floor - run.centre.y;
            run.centre.y += std::fabs(climb) > kJump ? climb : climb * (1.0f - std::exp(-kEase * seconds));
            const Vector3 away(head.x - run.centre.x, 0.0f, head.z - run.centre.z);
            const float far = away.magnitude();
            const float stride = run.event.stride;
            if (far > stride) run.centre = run.centre + away * ((far - stride) / far);
        }

        void Carry(Vector3& ice, Vector3 head) {
            const Vector3 away(head.x - ice.x, 0.0f, head.z - ice.z);
            const float far = away.magnitude();
            if (far > kOnIce) ice = ice + away * ((far - kOnIce) / far);
        }

        void MoveIce(Running& run) {
            constexpr float kClose = 25.0f;
            const Vector3 me = player->Head()->GetPosition();
            std::vector<NetPlayer*> waiting;
            for (NetPlayer* other : Mods::OtherPlayers()) {
                ::Transform* head = other->Part("head");
                if (head && head->Alive() && Vector3::Distance(head->GetPosition(), me) < kClose) waiting.push_back(other);
            }
            for (std::size_t i = 0; i < run.riders.size(); ++i) {
                Rider& rider = run.riders[i];
                Vector3 head = me;
                bool here = i == 0;
                if (!here) {
                    auto found = std::find(waiting.begin(), waiting.end(), rider.here ? rider.player.Get() : nullptr);
                    if (found == waiting.end() && !rider.here) found = std::find_if(waiting.begin(), waiting.end(), [&](NetPlayer* other) {
                        return std::none_of(run.riders.begin() + 1, run.riders.end(), [other](const Rider& taken) { return taken.here && taken.player.Get() == other; });
                    });
                    here = found != waiting.end();
                    if (here) {
                        head = (*found)->Part("head")->GetPosition();
                        if (!rider.here) rider.player.Set(*found);
                    }
                }
                if (here && !rider.here) rider.ice = head;
                rider.here = here;
                if (here) Carry(rider.ice, head);
                run.stage->Float(static_cast<int>(i), here ? std::optional(rider.ice) : std::nullopt);
            }
        }

        void Switch(Running& run, float time, float seconds) {
            constexpr float kEdge = 0.25f;
            constexpr float kUpTime = 0.35f;
            constexpr float kDownTime = 0.5f;
            const Timeline& times = run.stage->Times();
            const bool wanted = !run.ending && run.map.Ready() && run.show.placed && time >= times.hideFrom && time < times.hideTo;
            if (wanted == run.visible) {
                run.flash = std::max(run.flash - seconds / kDownTime, 0.0f);
                return;
            }
            const bool covered = !run.ending && time - (wanted ? times.hideFrom : times.hideTo) < kEdge;
            if (!covered) {
                run.flash = std::min(run.flash + seconds / kUpTime, 1.0f);
                if (run.flash < 1.0f) return;
            }
            run.visible = wanted;
            if (wanted) run.map.Hide();
            else run.map.Show();
        }

        void Buzz(Running& run, float time) {
            constexpr float kLate = 0.3f;
            const auto& buzzes = run.stage->Times().buzzes;
            for (; run.buzz < buzzes.size() && buzzes[run.buzz].time <= time; ++run.buzz) {
                const Timeline::Buzz& buzz = buzzes[run.buzz];
                if (!run.visible || time - buzz.time > kLate) continue;
                for (const bool left : {true, false}) Scene::Vibrate(left, buzz.strength, buzz.seconds);
            }
        }

        void Lighten(Running& run, float gravity) {
            constexpr float kEase = 0.6f;
            const float seconds = DeltaTime();
            run.light = std::clamp(run.light + (run.visible ? kEase : -kEase) * seconds, 0.0f, 1.0f);
            if (run.light > 0.0f) AddVelocity(player->Gravity() * ((gravity - 1.0f) * run.light * seconds));
        }

        void ShowFrame(Running& run) {
            const double clock = Runtime::Now();
            const auto seconds = static_cast<float>(std::clamp(clock - run.frame, 0.0, 0.1));
            const auto time = static_cast<float>(Time(run));
            run.frame = clock;
            Stage& stage = *run.stage;
            Follow(run, seconds);
            stage.Place(run.centre, run.show.yaw);
            MoveIce(run);
            if (clock < run.warm) return stage.Light(time, false, 0.0f);
            Switch(run, time, seconds);
            const Timeline& times = stage.Times();
            stage.Pose(time);
            stage.Light(time, run.visible, run.flash);
            if (!run.words) return;
            const Vector3 board = Scene::Turn(Scene::Euler(0.0f, run.show.yaw, 0.0f), {times.words[0], run.eyes + times.words[1], times.words[2]});
            run.words->Draw(run.centre + board, Scene::Euler(0.0f, run.show.yaw, 0.0f), time, run.visible && time >= times.wordsFrom && time < times.wordsTo, seconds);
        }

        void Count(Running& run) {
            if (!run.countdown) return;
            const double left = -Time(run);
            if (run.ending || left < -Countdown::kStay) return run.countdown.reset();
            const double clock = Runtime::Now();
            const auto seconds = static_cast<float>(std::clamp(clock - run.counted, 0.0, 0.1));
            run.counted = clock;
            run.countdown->Draw(left, player->Head()->GetPosition(), player->Head()->GetForward(), seconds);
        }

        bool Over(const Running& run) {
            if (run.ending) return !run.visible && run.flash <= 0.0f;
            return run.stage && run.warm > 0.0 && !run.visible && Time(run) >= run.stage->Times().end;
        }

        void Step() {
            constexpr float kLastLook = 1.5f;
            Listen();
            if (!now) return;
            Running& run = *now;
            Protect();
            WatchOwner(run);
            if (Over(run)) return Forget();
            if (!run.ending) {
                Prepare(run);
                Settle(run);
            }
            Sing(run);
            const bool still = Runtime::Now() - framed > 0.2;
            if (still) Count(run);
            if (!run.stage) return;
            run.map.Step();
            if (run.warm == 0.0) return;
            const auto time = static_cast<float>(Time(run));
            if (!run.looked && time > run.stage->Times().hideFrom - kLastLook) {
                run.looked = true;
                run.map.Look();
            }
            if (still) ShowFrame(run);
            Lighten(run, run.stage->Times().gravity);
            Buzz(run, time);
        }

        void NewFrame(void* self, void* method) {
            oldFrame(self, method);
            if (self != player || !Here()) return;
            Message::Frame();
            if (!now) return;
            framed = Runtime::Now();
            Safely([] {
                Count(*now);
                if (now->warm > 0.0) ShowFrame(*now);
            });
        }

        void Answer(Event& event, bool worked, const std::string& problem) {
            if (worked) return;
            Runtime::Notify(event.title, problem);
            Turn(event, false);
        }

        void Ask(Event& event) {
            if (leaving) return;
            pressed = Runtime::Now();
            asked = &event;
            std::string problem;
            if (Online::Role() != Online::kOwner) problem = "Only the owner can start this";
            else if (!Options::watchEvents.On()) problem = "Turn on Watch The Owner's Events first";
            else if (event.missing && Song(event).empty()) problem = event.missing;
            if (!problem.empty()) return Answer(event, false, problem);
            Online::Show show;
            show.name = event.name;
            show.everywhere = Options::eventScope.Int() == 1;
            show.guard = Options::protectEvents.On();
            guarded = show.guard;
            Aim(show);
            Online::PlayShow(show, [&event](bool worked, const std::string& why) { Answer(event, worked, why); });
        }

        void Watch(Event& event) {
            constexpr double kAnswerWait = 20.0;
            if ((!now || &now->event != &event) && Runtime::Now() - pressed > kAnswerWait) Turn(event, false);
        }

        void Stop(Event& event) {
            if (leaving) return;
            if (now && &now->event == &event && now->show.mine) return End(*now, "You stopped the event", true);
            const std::optional<Online::Show> live = Online::CurrentShow();
            if (live && live->mine && live->name == event.name) StopForAll();
        }
    }

    void Skip() {
        if (Online::Role() != Online::kOwner) return;
        Online::SkipShow([](bool worked, const std::string& why) {
            Runtime::Post([worked, why] {
                if (!worked) Runtime::Notify(Category::kEvents, why);
            });
        });
    }

    void InstallHooks() {
        MapHide::InstallHooks();
        Hook("GorillaLocomotion", "OnUpdate", 0, NewFrame, oldFrame);
    }

    void Tick() {
        if (Here()) Safely(Step);
    }

    void Register() {
        for (Event& event : events) {
            event.toggle = &Registry::AddToggle(Category::kEvents, event.title, event.about, [&event] { Watch(event); }, [&event] { Ask(event); }, [&event] { Stop(event); });
            event.toggle->supported = Stage::Supported;
            event.toggle->shown = [] { return Online::Role() == Online::kOwner; };
            event.toggle->remembered = false;
        }
        Mod& skip = Registry::AddButton(Category::kEvents, "Skip 10 Seconds", "Jumps the running event 10 seconds ahead for everyone", Skip);
        skip.shown = [] { return Online::Role() == Online::kOwner; };
    }
}
