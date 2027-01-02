#include "Tutorial.hpp"

#include "Core.hpp"
#include "HandMenu.hpp"
#include "Lesson.hpp"
#include "Pages.hpp"
#include "RobotVoice.hpp"
#include "Room.hpp"
#include "Online.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <exception>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace BloodedVR::Tutorial {
    namespace {
        constexpr const char* kTitle = "Tutorial";
        constexpr const char* kBot = "Blood Bot";
        constexpr const char* kNote = "tutorial";
        constexpr const char* kAsk = "ask";
        constexpr const char* kAnswered = "answered";
        constexpr double kAskAfter = 6.0;
        constexpr double kTravelTime = 45.0;
        constexpr double kSettle = 3.0;
        constexpr double kRemind = 25.0;
        constexpr double kNod = 0.5;

        enum class Stage { Off, Asking, Travelling, Teaching, Leaving };

        struct Speech {
            std::vector<std::int16_t> samples;
            std::atomic<bool> ready{false};
            std::atomic<bool> unwanted{false};
        };

        Stage stage = Stage::Off;
        bool looked = false;
        double askAt = 0.0;
        std::string code;
        double giveUp = 0.0;
        double arrived = 0.0;
        bool laser = false;
        std::vector<Lesson::Step> steps;
        std::size_t at = 0;
        std::shared_ptr<Speech> speech;
        std::shared_ptr<Speech> next;
        double spoke = 0.0;
        double passed = 0.0;

        std::string Spoken(std::string text) {
            constexpr std::pair<std::string_view, std::string_view> kSaid[] = {{"Blooded.AC", "BloodedVR A C,"}, {"N/A", "N A"}};
            for (const auto& [written, said] : kSaid) {
                for (std::size_t place = text.find(written); place != std::string::npos; place = text.find(written, place + said.size())) text.replace(place, written.size(), said);
            }
            return text;
        }

        std::shared_ptr<Speech> Read(std::size_t index) {
            if (index >= steps.size()) return nullptr;
            auto made = std::make_shared<Speech>();
            std::thread([made, words = Spoken(steps[index].words)] {
                try {
                    if (!made->unwanted) made->samples = RobotVoice::Say(words);
                } catch (const std::exception&) {
                    made->samples.clear();
                }
                made->ready = true;
            }).detach();
            return made;
        }

        void Forget(std::shared_ptr<Speech>& unwanted) {
            if (unwanted) unwanted->unwanted = true;
            unwanted.reset();
        }

        double Length() {
            constexpr double kSecondsPerLetter = 0.07;
            return speech->samples.empty() ? static_cast<double>(steps[at].words.size()) * kSecondsPerLetter : static_cast<double>(speech->samples.size()) / RobotVoice::kRate;
        }

        float Loudness(double time) {
            constexpr std::size_t kWindow = RobotVoice::kRate / 25;
            constexpr double kLoud = 9000.0;
            if (time < 0.0) return 0.0f;
            const auto from = static_cast<std::size_t>(time * RobotVoice::kRate);
            if (from + kWindow >= speech->samples.size()) return 0.0f;
            double power = 0.0;
            for (std::size_t i = from; i < from + kWindow; ++i) power += static_cast<double>(speech->samples[i]) * speech->samples[i];
            return static_cast<float>(std::min(std::sqrt(power / kWindow) / kLoud, 1.0));
        }

        void Speak(double now) {
            spoke = now;
            SoundBoard::Speak(speech->samples, RobotVoice::kRate);
        }

        void Open(std::size_t index, bool prepared) {
            SoundBoard::Hush();
            Forget(speech);
            if (!prepared) Forget(next);
            at = index;
            speech = next ? std::move(next) : Read(at);
            next = Read(at + 1);
            spoke = 0.0;
            passed = 0.0;
            if (steps[at].begin) steps[at].begin();
        }

        void Leave() {
            SoundBoard::Hush();
            Forget(speech);
            Forget(next);
            steps.clear();
            stage = Stage::Off;
            HandMenu::Teach(std::nullopt);
            if (laser) Options::menuStyle.Set(1.0f);
            laser = false;
        }

        void Stop() {
            Leave();
            Runtime::Notify(kTitle, "You find it again in Settings, it is called Start Tutorial");
        }

        void Advance() {
            if (at + 1 < steps.size()) return Open(at + 1, true);
            SoundBoard::Hush();
            stage = Stage::Leaving;
        }

        HandMenu::Choice Button(const char* label, bool strong, void (*press)()) {
            return {label, strong, [press] { Runtime::Post(press); }};
        }

        void Begin() {
            stage = Stage::Teaching;
            steps = Lesson::Steps();
            Open(0, false);
        }

        std::string NewCode() {
            constexpr std::string_view kLetters = "BCDFGHJKMNPQRTVWXZ2346789";
            constexpr int kLong = 6;
            std::random_device random;
            std::uniform_int_distribution<std::size_t> pick(0, kLetters.size() - 1);
            std::string made;
            for (int i = 0; i < kLong; ++i) made += kLetters[pick(random)];
            return made;
        }

        void Start() {
            if (stage != Stage::Off && stage != Stage::Asking) return;
            Config::SetNote(kNote, kAnswered);
            laser = Options::menuStyle.Int() == 1;
            Options::menuStyle.Set(0.0f);
            if (!Room::Supported()) return Begin();
            stage = Stage::Travelling;
            code = NewCode();
            giveUp = Runtime::Now() + kTravelTime;
            arrived = 0.0;
            Room::JoinOwn(code);
        }

        void Refuse() {
            Config::SetNote(kNote, kAnswered);
            Stop();
        }

        void Ask(double now) {
            if (!looked) {
                looked = true;
                askAt = now + kAskAfter;
                if (Config::FirstTime() && Config::Note(kNote).empty()) Config::SetNote(kNote, kAsk);
            }
            if (stage == Stage::Off && askAt > 0.0 && now >= askAt) {
                askAt = 0.0;
                if (Config::Note(kNote) == kAsk) stage = Stage::Asking;
            }
        }

        HandMenu::Card Question(const std::string& text, std::vector<HandMenu::Choice> choices) {
            HandMenu::Card card;
            card.title = kBot;
            card.text = text;
            card.choices = std::move(choices);
            return card;
        }

        void Travel(double now) {
            if (Room::Code() == code && arrived == 0.0) arrived = now;
            if ((arrived > 0.0 && now - arrived > kSettle) || now > giveUp) return Begin();
            HandMenu::Teach(Question("I am taking you to a room of your own. The code is " + code + ".", {Button("Stop", false, Stop)}));
        }

        void Teach(double now) {
            const Lesson::Step& step = steps[at];
            const bool closed = step.menu && !HandMenu::Look().open;
            if (spoke == 0.0 && speech->ready && !closed) Speak(now);
            const double time = spoke > 0.0 ? now - spoke : -1.0;
            const bool told = spoke > 0.0 && time > Length();
            if (passed == 0.0 && step.done && !closed && step.done()) passed = now;
            if (told && !closed && (step.done ? passed > 0.0 && now - passed > kNod : time > Length() + step.rest)) return Advance();
            if (told && !closed && passed == 0.0 && step.done && time > Length() + kRemind) Speak(now);

            HandMenu::Card card;
            card.title = kBot;
            card.count = std::to_string(at + 1) + " / " + std::to_string(steps.size());
            card.text = closed ? "The menu is closed. Open it again with the " + Lesson::MenuButton() + "." : step.words;
            card.progress = static_cast<float>(at + 1) / static_cast<float>(steps.size());
            card.voice = spoke > 0.0 ? Loudness(time) : 0.0f;
            if (!closed && passed == 0.0) card.mark = step.mark;
            card.choices = {Button("Stop", false, Stop), Button("Skip", true, Advance)};
            HandMenu::Teach(std::move(card));
        }
    }

    bool Running() { return stage != Stage::Off; }

    void Tick() {
        const double now = Runtime::Now();
        Ask(now);
        if (stage == Stage::Off) return;
        if (Runtime::Locked() || Runtime::Paused() || Options::menuStyle.Int() == 1) return Stop();
        if (stage == Stage::Asking) {
            HandMenu::Teach(Question("Welcome to Blooded.AC! Is this your first time here? I can take you to your own room and show you how the menu works.",
                                     {Button("No Thanks", false, Refuse), Button("Yes, Teach Me", true, Start)}));
        } else if (stage == Stage::Travelling) {
            Travel(now);
        } else if (stage == Stage::Teaching) {
            Teach(now);
        } else {
            HandMenu::Teach(Question("That was the tutorial. Do you want to go to a public room and play with other people?",
                                     {Button("Stay Here", false, Leave), Button("Public Room", true, [] {
                                          Leave();
                                          Online::JoinRandom([](bool worked, const std::string& name, const std::string& code) {
                                              if (!worked || code.empty()) {
                                                  Runtime::Notify("Tutorial", name.empty() ? "No public room was found" : name);
                                                  return;
                                              }
                                              Room::Join(code);
                                          });
                                      })}));
        }
    }

    void Register() {
        Registry::AddButton(Pages::kSettings, "Start Tutorial", "Blood Bot takes you to your own room and shows you how the menu works", Start);
    }
}
