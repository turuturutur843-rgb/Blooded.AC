#include "Fetch.hpp"
#include "Core.hpp"
#include "Link.hpp"
#include "Online.hpp"
#include "Sha256.hpp"

#include <json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <fstream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace BloodedVR {
    namespace {
        constexpr int kFormat = 1;
        constexpr std::size_t kLargest = 64u << 20;

        std::string FileName(const nlohmann::json& info, const char* key) {
            const std::string name = info.at(key).get<std::string>();
            const bool plain = !name.empty() && name.front() != '.' && std::all_of(name.begin(), name.end(), [](unsigned char letter) { return std::isalnum(letter) || letter == '.' || letter == '-' || letter == '_'; });
            if (!plain) throw std::runtime_error("The server sent a wrong file name");
            return name;
        }

        bool Same(const std::filesystem::path& file, const Net::Expected& expected) {
            std::error_code missing;
            if (std::filesystem::file_size(file, missing) != expected.size || missing) return false;
            std::ifstream stream(file, std::ios::binary);
            std::array<char, 65536> part{};
            Sha256 sum;
            while (stream.read(part.data(), part.size()), stream.gcount() > 0) sum.Add(part.data(), static_cast<std::size_t>(stream.gcount()));
            return sum.Finish() == expected.sha256;
        }

        void KeepOnly(const std::filesystem::path& folder, const std::vector<std::string>& names) {
            std::error_code ignored;
            std::vector<std::filesystem::path> old;
            for (std::filesystem::directory_iterator entry(folder, ignored), end; !ignored && entry != end; entry.increment(ignored)) {
                const std::string file = entry->path().filename().string();
                if (std::find(names.begin(), names.end(), file) == names.end()) old.push_back(entry->path());
            }
            for (const auto& file : old) std::filesystem::remove(file, ignored);
        }

        bool SoundInfo(const nlohmann::json& info, bool flat, std::string& name, Net::Expected& expected) {
            if (!info.is_object()) return false;
            const nlohmann::json* body = &info;
            if (body->contains("data") && (*body)["data"].is_object()) body = &(*body)["data"];
            const nlohmann::json* sound = body;
            if (body->contains("sound") && (*body)["sound"].is_object()) {
                sound = &(*body)["sound"];
            } else if (body->contains("song") && (*body)["song"].is_object()) {
                sound = &(*body)["song"];
            } else if (!flat) {
                return false;
            }
            if (!sound->is_object() || !sound->contains("file") || !sound->contains("size") || !sound->contains("sha256")) return false;
            name = FileName(*sound, "file");
            expected = {sound->at("size").get<std::size_t>(), sound->at("sha256").get<std::string>()};
            return true;
        }
    }

    struct Fetch::Body {
        std::atomic<bool> stopped{false};
        std::atomic<bool> downloading{false};
        std::mutex lock;
        std::optional<Files> files;
        int soundState = 0;
        std::filesystem::path soundFile;
        std::string problem;
    };

    void Fetch::Run(const std::shared_ptr<Body>& body, const std::string& show) {
        const nlohmann::json info = nlohmann::json::parse(Online::EventText(show, "quest.json"));
        if (info.at("format").get<int>() != kFormat) throw std::runtime_error("Update the menu to see this event");
        const std::string name = FileName(info, "file");
        const Net::Expected expected{info.at("size").get<std::size_t>(), info.at("sha256").get<std::string>()};
        if (expected.size > kLargest) throw std::runtime_error("The event is too big");
        std::string soundName;
        Net::Expected soundExpected;
        bool sound = SoundInfo(info, false, soundName, soundExpected);
        if (!sound) {
            try {
                sound = SoundInfo(nlohmann::json::parse(Online::EventText(show, "sound.json")), true, soundName, soundExpected);
            } catch (...) {
            }
        }
        const std::filesystem::path folder = Config::Folder() / "Events" / show;
        std::filesystem::create_directories(folder);
        KeepOnly(folder, sound ? std::vector<std::string>{name, soundName, soundName + ".part"} : std::vector<std::string>{name});
        bool firstSound = false;
        {
            std::scoped_lock guard(body->lock);
            if (body->soundState == 0) {
                body->soundState = 1;
                firstSound = true;
            }
        }
        if (firstSound && sound && soundExpected.size <= kLargest) {
            const std::filesystem::path target = folder / soundName;
            std::thread([body, show, soundName, target, soundExpected] {
                try {
                    if (!Same(target, soundExpected)) {
                        const std::filesystem::path part = target.parent_path() / (soundName + ".part");
                        Online::EventFile(show, soundName, part, soundExpected, [&body](std::size_t) { return !body->stopped.load(); });
                        std::filesystem::rename(part, target);
                    }
                    std::scoped_lock guard(body->lock);
                    body->soundFile = target;
                    body->soundState = 2;
                } catch (...) {
                    std::scoped_lock guard(body->lock);
                    body->soundState = 3;
                }
            }).detach();
        } else if (firstSound) {
            std::scoped_lock guard(body->lock);
            body->soundState = 3;
        }
        Files files{folder / name, ""};
        if (!Same(files.scenery, expected)) {
            body->downloading = true;
            const std::filesystem::path part = folder / (name + ".part");
            Online::EventFile(show, name, part, expected, [&body](std::size_t) { return !body->stopped.load(); });
            std::filesystem::rename(part, files.scenery);
        }
        if (info.contains("words") && info["words"].is_string()) {
            files.words = Online::EventText(show, FileName(info, "words"));
        }
        std::scoped_lock guard(body->lock);
        body->files = std::move(files);
    }

    Fetch::Fetch(const std::string& show) : body(std::make_shared<Body>()) {
        std::thread([body = body, show] {
            constexpr int kTries = 3;
            std::string problem = "The scenery could not be loaded";
            for (int i = 0; i < kTries && !body->stopped.load(); ++i) {
                if (i > 0) std::this_thread::sleep_for(std::chrono::seconds(2));
                try {
                    return Run(body, show);
                } catch (const nlohmann::json::exception&) {
                    problem = "The server sent a damaged answer";
                } catch (const std::exception& error) {
                    problem = error.what();
                } catch (...) {
                }
            }
            std::scoped_lock guard(body->lock);
            body->problem = problem;
        }).detach();
    }

    Fetch::~Fetch() { body->stopped = true; }

    bool Fetch::Downloading() const { return body->downloading.load(); }

    Fetch::SoundState Fetch::Sound(std::filesystem::path& file) const {
        std::scoped_lock guard(body->lock);
        if (body->soundState == 2) {
            file = body->soundFile;
            return SoundState::Ready;
        }
        if (body->soundState == 3) return SoundState::None;
        return SoundState::Waiting;
    }

    bool Fetch::Done(Files& files) const {
        std::scoped_lock guard(body->lock);
        if (!body->problem.empty()) throw std::runtime_error(body->problem);
        if (body->files) files = *body->files;
        return body->files.has_value();
    }
}
