#include "Message.hpp"

#include "Core.hpp"
#include "Game.hpp"
#include "Online.hpp"
#include "RobotVoice.hpp"
#include "Scene.hpp"
#include "Sound.hpp"
#include "WordBoard.hpp"

#include <android/log.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>

namespace BloodedVR::Message {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Message";
        constexpr const char* kTag = "BloodedAC";
        constexpr std::size_t kLongest = 2000;
        constexpr float kWide = 1.8f;
        constexpr const char* kFirst = "Prayer.txt";
        constexpr const char* kFirstText =
            "Hello there, BloodedVR users. I just wanted to send an announcement.\n"
            "Number one, update your menu if you haven't already. Go to the launcher and hit refresh.\n"
            "But I wanted to come on here for the real reason, and that's to let you know that someone cares for you, and somebody loves you.\n"
            "You might hear that a lot, but there is somebody out there that does care for you.\n"
            "I don't know if you're Christian or not, but I am. So let us pray.\n"
            "Dear Lord in heaven, I thank you for today.\n"
            "I thank you for everything you've given me and my menu users. Thank you for giving them the opportunity to even get online.\n"
            "Lord, I know you have a plan for all of us, and I wish you could just guide us through, and teach us how.\n"
            "Not teach us, but show us how you live, and how you want us to live.\n"
            "In Jesus' name I pray, amen.\n"
            "Goodbye, BloodedVR users.\n";

        struct Talk {
            std::string words;
            std::vector<std::int16_t> samples;
        };

        struct View {
            explicit View(const std::string& lines) : words(lines, kWide) {}
            bool Alive() const { return holder.Alive() && dim.Alive() && words.Alive(); }

            Scene::Holder holder{false};
            Scene::Surface dim{holder, Scene::Depth::Decal, 0};
            Canvas::Mesh mesh;
            WordBoard words;
        };

        struct Running {
            std::string words;
            double started = 0.0;
            double ends = 0.0;
            double frame = 0.0;
            float shade = 0.0f;
            Vector3 ahead{0.0f, 0.0f, 1.0f};
            std::unique_ptr<View> view;
        };

        std::mutex lock;
        std::optional<Talk> ready;
        std::atomic<int> ticket{0};
        std::atomic<std::uint32_t> picked{0};
        std::unique_ptr<Running> now;

        std::vector<std::string> Lines(const std::string& text) {
            constexpr std::size_t kClause = 40;
            constexpr std::size_t kMost = 100;
            std::vector<std::string> lines;
            std::string line;
            const auto finish = [&] {
                const auto letter = [](unsigned char c) { return std::isalnum(c) != 0; };
                const std::size_t first = line.find_first_not_of(' ');
                if (std::any_of(line.begin(), line.end(), letter)) lines.push_back(line.substr(first, line.find_last_not_of(' ') - first + 1));
                line.clear();
            };
            for (std::size_t i = 0; i < text.size(); ++i) {
                const char c = text[i];
                const bool space = std::isspace(static_cast<unsigned char>(c)) != 0;
                line += space ? ' ' : c;
                const bool gap = i + 1 == text.size() || std::isspace(static_cast<unsigned char>(text[i + 1]));
                const bool stop = c == '\n' || (gap && std::string_view(".!?").find(c) != std::string_view::npos);
                const bool pause = gap && line.size() >= kClause && std::string_view(",;:").find(c) != std::string_view::npos;
                if (stop || pause || (space && line.size() >= kMost)) finish();
            }
            finish();
            return lines;
        }

        Talk Speak(const std::string& text, int mine) {
            constexpr double kLead = 1.2;
            constexpr double kPause = 0.12;
            constexpr double kStop = 0.4;
            const auto rest = [](Talk& talk, double seconds) { talk.samples.resize(talk.samples.size() + static_cast<std::size_t>(seconds * RobotVoice::kRate)); };
            Talk talk;
            rest(talk, kLead);
            for (const std::string& line : Lines(text)) {
                if (mine != ticket.load()) return {};
                const double at = static_cast<double>(talk.samples.size()) / RobotVoice::kRate;
                char time[24];
                std::snprintf(time, sizeof time, "[%d:%05.2f]", static_cast<int>(at / 60.0), std::fmod(at, 60.0));
                const std::vector<std::int16_t> speech = RobotVoice::Say(line);
                talk.words += time + line + "\n";
                talk.samples.insert(talk.samples.end(), speech.begin(), speech.end());
                rest(talk, std::string_view(".!?").find(line.back()) == std::string_view::npos ? kPause : kStop);
            }
            return talk;
        }

        void Quiet() {
            ++ticket;
            {
                std::scoped_lock guard(lock);
                ready.reset();
            }
            if (!now) return;
            now->ends = std::min(now->ends, Runtime::Now());
            SoundBoard::Stop();
        }

        void Take(const std::string& text) {
            Quiet();
            if (text.empty() || !Options::watchEvents.On()) return;
            Runtime::Notify("Message From The Owner", "Not now? Turn off Watch The Owner's Events in Online");
            std::thread([text = text.substr(0, kLongest), mine = ticket.load()] {
                Talk talk = Speak(text, mine);
                std::scoped_lock guard(lock);
                if (mine == ticket.load() && !talk.words.empty()) ready = std::move(talk);
            }).detach();
        }

        void Begin() {
            std::optional<Talk> talk;
            {
                std::scoped_lock guard(lock);
                talk.swap(ready);
            }
            if (!talk) return;
            now = std::make_unique<Running>();
            now->words = std::move(talk->words);
            now->started = now->frame = Runtime::Now();
            now->ends = now->started + static_cast<double>(talk->samples.size()) / RobotVoice::kRate;
            SoundBoard::PlaySamples("Message", talk->samples, RobotVoice::kRate);
            __android_log_print(ANDROID_LOG_INFO, kTag, "message: %.1f s", now->ends - now->started);
        }

        void Show(Running& run) {
            constexpr float kFade = 1.0f;
            constexpr float kDark = 0.8f;
            constexpr float kSheet = 5.0f;
            constexpr float kNear = 1.0f;
            constexpr float kFar = 2.0f;
            constexpr float kBelow = 0.45f;
            constexpr float kFollow = 3.0f;
            constexpr float kLevel = 0.2f;
            const double clock = Runtime::Now();
            const auto seconds = static_cast<float>(std::clamp(clock - run.frame, 0.0, 0.1));
            run.frame = clock;
            if (!Options::watchEvents.On()) Quiet();
            const bool on = clock < run.ends;
            const float wanted = on ? 1.0f : 0.0f;
            run.shade += std::clamp(wanted - run.shade, -seconds / kFade, seconds / kFade);
            if (!on && run.shade <= 0.0f) return now.reset();
            const Vector3 head = player->Head()->GetPosition();
            const Vector3 forward = player->Head()->GetForward();
            const Vector3 flat(forward.x, 0.0f, forward.z);
            const bool level = flat.magnitude() > kLevel;
            if (!run.view || !run.view->Alive()) {
                run.view = std::make_unique<View>(run.words);
                if (level) run.ahead = flat;
            }
            if (level) run.ahead = run.ahead + (flat * (1.0f / flat.magnitude()) - run.ahead) * (1.0f - std::exp(-kFollow * seconds));
            const Vector3 ahead = run.ahead * (1.0f / std::max(run.ahead.magnitude(), 0.01f));
            View& view = *run.view;
            view.mesh.Clear();
            Canvas::Painter paint(view.mesh, Pack::LoadFont());
            paint.Box({-kSheet * 0.5f, -kSheet * 0.5f, kSheet, kSheet}, 0.0f, {0.0f, 0.0f, 0.0f, kDark * run.shade});
            view.holder.SetWorld(head + forward * kNear, player->Head()->GetRotation());
            view.dim.Draw(view.mesh);
            const float yaw = std::atan2(ahead.x, ahead.z) * 57.29578f;
            view.words.Draw(head + ahead * kFar - Vector3(0.0f, kBelow, 0.0f), Scene::Euler(0.0f, yaw, 0.0f), static_cast<float>(clock - run.started), on, seconds);
        }

        const std::filesystem::path& Folder() {
            static const std::filesystem::path folder = Config::Folder() / "Messages";
            return folder;
        }
    }

    std::vector<std::string> Names() {
        constexpr double kKeep = 3.0;
        static std::vector<std::string> names;
        static double looked = -kKeep;
        if (Runtime::Now() - looked < kKeep) return names;
        looked = Runtime::Now();
        std::error_code problem;
        if (std::filesystem::create_directories(Folder(), problem)) std::ofstream(Folder() / kFirst) << kFirstText;
        names.clear();
        for (std::filesystem::directory_iterator entry(Folder(), problem), end; !problem && entry != end; entry.increment(problem)) {
            if (entry->path().extension() == ".txt") names.push_back(entry->path().stem().string());
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    void Send(const std::string& text) {
        if (text.size() > kLongest) return Runtime::Notify(kTitle, "That is too long, " + std::to_string(kLongest) + " letters is the most");
        const int scope = Options::messageScope.Int();
        const char* to = scope == kEveryone ? "all" : scope == kUser ? "user" : "room";
        Online::SendMessage(text, to, picked.load(), [](bool worked, const std::string& answer) {
            Runtime::Notify(kTitle, worked ? "Sent to " + answer + (answer == "1" ? " menu user" : " menu users") : answer);
        });
    }

    void SendSaved(const std::string& name) {
        std::ifstream file(Folder() / (name + ".txt"), std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(file), {}};
        constexpr std::string_view kMark = "\xEF\xBB\xBF";
        if (text.starts_with(kMark)) text.erase(0, kMark.size());
        Send(text);
    }

    void StopAll() {
        Online::StopMessage([](bool worked, const std::string& problem) { Runtime::Notify(kTitle, worked ? "Stopped for everyone" : problem); });
    }

    void Pick(std::uint32_t user) { picked = user; }
    std::uint32_t Picked() { return picked.load(); }

    void Frame() {
        try {
            if (!now) Begin();
            if (now) Show(*now);
        } catch (const std::exception& error) {
            __android_log_print(ANDROID_LOG_WARN, kTag, "message: %s", error.what());
            SoundBoard::Stop();
            now.reset();
        }
    }

    void Register() { Online::SetMessage(Take); }
}
