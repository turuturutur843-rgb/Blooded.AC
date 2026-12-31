#include "Concert.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Fetch.hpp"
#include "Hook.hpp"
#include "MapHide.hpp"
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
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::Concert {
    using namespace Game;

    namespace {
        struct ShowDef {
            const char* title;
            const char* name;
            double tooLate;
            float stride;
            const char* about;
        };

        constexpr ShowDef kShows[] = {
            {"Titanic Concert", "titanic", 165.0, 8.0f, "Starts the Titanic concert globally for connected Blooded.AC users in every room, with the sound downloaded automatically"},
            {"New Year 2027", "newyear", 208.0, 8.0f, "Starts the New Year 2027 event globally for connected Blooded.AC users in every room: a night-sky look back at 2026 with a live countdown to midnight, fireworks and music, downloaded automatically"},
            {"Travis Concert", "travis", 180.0, 8.0f, "Starts the Travis concert globally for connected Blooded.AC users in every room, with the stage and music downloaded automatically"},
            {"Stickman Fight", "fight", 285.0, 4.0f, "Starts the five-minute fight between Boreal and Cinder, with ice, lava, scenery and music downloaded automatically"},
        };
        constexpr std::size_t kShowCount = sizeof(kShows) / sizeof(kShows[0]);

        constexpr const char* kTag = "Blooded.AC";
        constexpr double kVoiceDelay = 0.2;
        constexpr double kWarmUp = 0.7;
        constexpr float kOnIce = 1.4f;

        struct Rider {
            Ref<NetPlayer> player;
            Vector3 ice;
            bool here = false;
        };

        struct Running {
            Online::Show show;
            const ShowDef* def = nullptr;
            Mod* toggle = nullptr;
            Fetch fetch;
            Fetch::Files files;
            std::unique_ptr<Stage> stage;
            std::unique_ptr<WordBoard> words;
            MapHide map;
            std::string song;
            bool soundStarted = false;
            double began = Runtime::Now();
            double frame = began;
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

            Running(const Online::Show& show, const ShowDef* def, Mod* toggle) : show(show), def(def), toggle(toggle), fetch(show.name) {}
        };

        std::unique_ptr<Running> now;
        std::array<Mod*, kShowCount> toggles{};
        int finished = 0;
        double pressed = 0.0;
        double framed = 0.0;
        void (*oldFrame)(void*, void*) = nullptr;

        std::size_t IndexOf(const std::string& name) {
            for (std::size_t i = 0; i < kShowCount; ++i) {
                if (name == kShows[i].name) return i;
            }
            return kShowCount;
        }

        double Time(const Running& run) { return Runtime::Now() - run.show.start - (run.show.mine ? 0.0 : kVoiceDelay); }

        bool Here() {
            const auto alive = [](auto* object) { return object && object->Alive(); };
            return alive(player) && alive(player->Head());
        }

        std::string Song() {
            const auto has = [](const std::string& name, const std::string& word) {
                const auto same = [](unsigned char left, unsigned char right) { return std::tolower(left) == right; };
                return std::search(name.begin(), name.end(), word.begin(), word.end(), same) != name.end();
            };
            const std::vector<std::string> names = SoundBoard::Names();
            const auto found = std::find_if(names.begin(), names.end(), [&](const std::string& name) { return has(name, "juice") && has(name, "titanic"); });
            return found == names.end() ? "" : *found;
        }

        void TurnOff(Mod* toggle) {
            if (!toggle) return;
            Runtime::Post([toggle] { Runtime::SetEnabled(*toggle, false, false); });
        }

        void StopForAll() { Online::StopShow([](bool, const std::string&) {}); }

        void Forget() {
            if (!now) return;
            if (Options::watchEvents.On()) finished = now->show.id;
            if (now->soundStarted) SoundBoard::Stop();
            if (now->show.mine && pressed <= now->began) TurnOff(now->toggle);
            now.reset();
        }

        void Fail(const std::string& reason) {
            __android_log_print(ANDROID_LOG_WARN, kTag, "event: stopped, %s", reason.c_str());
            const char* title = now && now->def ? now->def->title : "Blooded.AC";
            Runtime::Notify(title, reason);
            if (now && now->show.mine) StopForAll();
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

        void Start(const Online::Show& show, const ShowDef* def, Mod* toggle) {
            now = std::make_unique<Running>(show, def, toggle);
            const double left = -Time(*now);
            __android_log_print(ANDROID_LOG_INFO, kTag, "event: %s %s, %.1f s to go", def->name, show.mine ? "mine" : "from the owner", left);
            const std::string wait = "Starts in " + std::to_string(static_cast<int>(std::lround(left))) + " seconds";
            Runtime::Notify(def->title, left < 1.0 ? "Already running, you join in a moment" : wait);
        }

        void End(Running& run, const std::string& reason) {
            if (run.ending) return;
            run.ending = true;
            if (run.show.mine) StopForAll();
            if (!reason.empty()) Runtime::Notify(run.def->title, reason);
        }

        void Listen() {
            const std::optional<Online::Show> live = Online::CurrentShow();
            if (now) {
                if (!live || live->id != now->show.id) End(*now, "The event was stopped");
                else if (live->start < now->show.start - 0.05) {
                    now->show.start = live->start;
                    now->soundStarted = false;
                } else now->show.start = live->start;
                if (!Options::watchEvents.On()) End(*now, "");
                return;
            }
            if (!live || live->id == finished || !Options::watchEvents.On()) return;
            const std::size_t index = IndexOf(live->name);
            if (index >= kShowCount) return;
            const ShowDef* def = &kShows[index];
            if (Runtime::Now() - live->start > def->tooLate) finished = live->id;
            else Start(*live, def, toggles[index]);
        }

        void StartSound(Running& run) {
            if (run.soundStarted) return;
            std::filesystem::path file;
            switch (run.fetch.Sound(file)) {
                case Fetch::SoundState::Waiting:
                    return;
                case Fetch::SoundState::Ready:
                    run.soundStarted = true;
                    SoundBoard::PlayPathAt(run.def->title, file, run.show.start);
                    return;
                case Fetch::SoundState::None:
                    run.soundStarted = true;
                    if (std::string(run.def->name) == "titanic") {
                        run.song = Song();
                        if (!run.song.empty()) SoundBoard::PlayAt(run.song, run.show.start);
                    }
                    return;
            }
        }

        void Prepare(Running& run) {
            if (!run.stage) {
                if (run.fetch.Downloading() && !run.told) {
                    run.told = true;
                    Runtime::Notify(run.def->title, "Getting the scenery, this happens only once");
                }
                if (!run.fetch.Done(run.files)) return;
                run.stage = std::make_unique<Stage>(run.files.scenery);
                run.map.Look();
                return;
            }
            if (run.warm > 0.0 || !run.stage->Load()) return;
            run.warm = Runtime::Now() + kWarmUp;
            run.map.Spare(run.stage->Root());
            run.words = std::make_unique<WordBoard>(run.files.words, run.stage->Times().wordsWidth);
            run.stage->Wake();
            __android_log_print(ANDROID_LOG_INFO, kTag, "event: %s scenery ready at %.1f s", run.def->name, Time(run));
        }

        void Follow(Running& run, float seconds) {
            constexpr float kDeepest = 8.0f;
            constexpr float kTall = 1.5f;
            constexpr float kJump = 3.0f;
            constexpr float kEase = 4.0f;
            const Vector3 head = player->Head()->GetPosition();
            RaycastHit hit;
            if (run.look.Due(0.1) && FindWall(head, kDown, hit, kDeepest)) run.floor = hit.point.y;
            else if (!run.placed) run.floor = head.y - kTall;
            if (!run.placed) {
                run.placed = true;
                run.centre = {run.show.x, run.floor, run.show.z};
                run.eyes = std::clamp(head.y - run.floor, 0.6f, 2.0f);
            }
            const float climb = run.floor - run.centre.y;
            run.centre.y += std::fabs(climb) > kJump ? climb : climb * (1.0f - std::exp(-kEase * seconds));
            const Vector3 away(head.x - run.centre.x, 0.0f, head.z - run.centre.z);
            const float far = away.magnitude();
            if (far > run.def->stride) run.centre = run.centre + away * ((far - run.def->stride) / far);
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
            const bool wanted = !run.ending && run.map.Ready() && time >= times.hideFrom && time < times.hideTo;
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
            if (::Camera* eye = ::Camera::GetMain(); eye && eye->Alive()) stage.Fit(eye->GetTransform()->GetPosition(), eye->GetFarClipPlane());
            MoveIce(run);
            if (clock < run.warm) return stage.Light(time, false, 0.0f);
            Switch(run, time, seconds);
            const Timeline& times = stage.Times();
            stage.Pose(time);
            stage.Light(time, run.visible, run.flash);
            const Vector3 board = Scene::Turn(Scene::Euler(0.0f, run.show.yaw, 0.0f), {times.words[0], run.eyes + times.words[1], times.words[2]});
            run.words->Draw(run.centre + board, Scene::Euler(0.0f, run.show.yaw, 0.0f), time, run.visible && time >= times.wordsFrom && time < times.wordsTo, seconds);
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
            if (Over(run)) return Forget();
            if (!run.ending) {
                StartSound(run);
                if (!run.ending) Prepare(run);
            }
            if (!run.stage) return;
            run.map.Step();
            if (run.warm == 0.0) return;
            const auto time = static_cast<float>(Time(run));
            if (!run.looked && time > run.stage->Times().hideFrom - kLastLook) {
                run.looked = true;
                run.map.Look();
            }
            if (Runtime::Now() - framed > 0.2) ShowFrame(run);
            Lighten(run, run.stage->Times().gravity);
            Buzz(run, time);
        }

        void NewFrame(void* self, void* method) {
            oldFrame(self, method);
            if (!now || now->warm == 0.0 || self != player || !Here()) return;
            framed = Runtime::Now();
            Safely([] { ShowFrame(*now); });
        }

        void Answer(Mod* toggle, bool worked, const std::string& problem) {
            Runtime::Post([toggle, worked, problem] {
                if (worked) return;
                Runtime::Notify(toggle ? toggle->name : "Blooded.AC", problem);
                if (toggle) Runtime::SetEnabled(*toggle, false, false);
            });
        }

        void Ask(std::size_t index) {
            const ShowDef& def = kShows[index];
            Mod* toggle = toggles[index];
            pressed = Runtime::Now();
            std::string problem;
            if (Online::Role() != Online::kOwner) problem = "Only the owner can start this";
            else if (!Options::watchEvents.On()) problem = "Turn on Watch The Owner's Events first";

            if (!problem.empty()) return Answer(toggle, false, problem);
            const Vector3 place = player->Head()->GetPosition();
            const Vector3 ahead = Flat(player->Head()->GetForward());
            Online::PlayShow(def.name, place.x, place.y, place.z, std::atan2(ahead.x, ahead.z) * 57.29578f, [toggle](bool worked, const std::string& why) { Answer(toggle, worked, why); });
        }

        void Watch(std::size_t index) {
            constexpr double kAnswerWait = 20.0;
            if (now && now->def == &kShows[index]) return;
            if (!now && Runtime::Now() - pressed > kAnswerWait) TurnOff(toggles[index]);
        }

        void Stop() {
            if (now && now->show.mine) End(*now, "You stopped the event");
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
        for (std::size_t i = 0; i < kShowCount; ++i) {
            const ShowDef& def = kShows[i];
            Mod& mod = Registry::AddToggle(Category::kEvents, def.title, def.about, [i] { Watch(i); }, [i] { Ask(i); }, Stop);
            mod.supported = Stage::Supported;
            mod.shown = [] { return Online::Role() == Online::kOwner; };
            mod.remembered = false;
            toggles[i] = &mod;
        }
        Mod& skip = Registry::AddButton(Category::kEvents, "Skip 10 Seconds", "Jumps the running event 10 seconds ahead for everyone", Skip);
        skip.shown = [] { return Online::Role() == Online::kOwner; };
    }
}
