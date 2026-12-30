#include "OnlineSounds.hpp"
#include "Core.hpp"
#include "Link.hpp"
#include "Sound.hpp"

#include <json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace BloodedVR::OnlineSounds {
    namespace {
        constexpr Net::Address kSite{"www.myinstants.com", 443, true};
        constexpr const char* kTitle = "Online Sounds";
        constexpr const char* kFolder = "Online";
        constexpr const char* kIndex = "names.json";
        constexpr std::string_view kSounds = "/media/sounds/";
        constexpr std::size_t kBiggest = 12u << 20;
        constexpr std::size_t kLongestName = 48;
        constexpr std::size_t kAtOnce = 3;
        constexpr int kMissing = 404;

        struct State {
            View view;
            int page = 0;
            int ticket = 0;
            std::string wanted;
            std::set<std::string> loading;
            std::optional<std::map<std::string, std::string>> saved;
        };

        std::mutex lock;
        State state;

        std::filesystem::path Folder() { return SoundBoard::Folder() / kFolder; }

        std::string Encode(std::string_view text, std::string_view plain) {
            constexpr char digits[] = "0123456789ABCDEF";
            std::string out;
            for (const char letter : text) {
                const auto code = static_cast<unsigned char>(letter);
                if (code < 128 && (std::isalnum(code) || plain.find(letter) != std::string_view::npos)) {
                    out += letter;
                } else {
                    out += '%';
                    out += digits[code >> 4];
                    out += digits[code & 15];
                }
            }
            return out;
        }

        void Letter(std::string& out, long code) {
            if (code < 0x80) {
                out += static_cast<char>(code);
            } else if (code < 0x800) {
                out += static_cast<char>(0xC0 | code >> 6);
                out += static_cast<char>(0x80 | (code & 0x3F));
            }
        }

        std::string Decode(std::string_view text) {
            constexpr std::array<std::pair<std::string_view, char>, 6> names{{{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '}}};
            std::string out;
            for (std::size_t i = 0; i < text.size(); ++i) {
                const std::size_t end = text[i] == '&' ? text.find(';', i) : std::string_view::npos;
                if (end == std::string_view::npos || end - i > 9 || end - i < 2) {
                    out += text[i];
                    continue;
                }
                const std::string word(text.substr(i + 1, end - i - 1));
                const auto known = std::find_if(names.begin(), names.end(), [&](const auto& name) { return name.first == word; });
                if (known != names.end()) out += known->second;
                else if (word[0] == '#') Letter(out, std::max(word[1] == 'x' || word[1] == 'X' ? std::strtol(word.c_str() + 2, nullptr, 16) : std::strtol(word.c_str() + 1, nullptr, 10), 32L));
                else out += text.substr(i, end - i + 1);
                i = end;
            }
            return out;
        }

        std::string Clean(std::string_view text) {
            constexpr std::string_view kept = " !#$%&'()+,-.;=@[]_~";
            std::string out;
            for (std::size_t i = 0; i < text.size() && out.size() < kLongestName; ++i) {
                const auto code = static_cast<unsigned char>(text[i]);
                if (code == 0xC3 && i + 1 < text.size()) {
                    out += text[i];
                    out += text[++i];
                } else if (code < 128 && (std::isalnum(code) || kept.find(text[i]) != std::string_view::npos)) {
                    if (text[i] != ' ' || (!out.empty() && out.back() != ' ')) out += text[i];
                } else if (code < 128 && !out.empty() && out.back() != ' ') {
                    out += ' ';
                }
            }
            while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
            out.erase(0, std::min(out.find_first_not_of(" ."), out.size()));
            return out;
        }

        std::string Ending(const std::string& path) {
            const std::size_t dot = path.rfind('.');
            std::string ending = dot == std::string::npos ? "" : path.substr(dot);
            for (char& letter : ending) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            return ending;
        }

        bool Playable(const std::string& path) {
            const std::string ending = Ending(path);
            return ending == ".mp3" || ending == ".wav" || ending == ".ogg" || ending == ".m4a";
        }

        bool IsSound(const std::filesystem::path& file) {
            std::ifstream stream(file, std::ios::binary);
            std::array<char, 128> head{};
            stream.read(head.data(), head.size());
            return stream.gcount() == static_cast<std::streamsize>(head.size()) && head[0] != '<';
        }

        std::map<std::string, std::string>& Saved() {
            if (state.saved) return *state.saved;
            state.saved.emplace();
            std::ifstream stream(Folder() / kIndex);
            const nlohmann::json index = nlohmann::json::parse(stream, nullptr, false);
            if (!index.is_object()) return *state.saved;
            for (const auto& [path, file] : index.items()) {
                if (file.is_string()) state.saved->emplace(path, file.get<std::string>());
            }
            return *state.saved;
        }

        std::string SavedFile(const std::string& path) {
            const auto found = Saved().find(path);
            return found == Saved().end() ? "" : std::string(kFolder) + "/" + found->second;
        }

        std::string FreeName(const std::string& name, const std::string& path) {
            const std::string ending = Ending(path);
            std::error_code unknown;
            for (int number = 1;; ++number) {
                const std::string file = name + (number > 1 ? " " + std::to_string(number) : "") + ending;
                if (!std::filesystem::exists(Folder() / file, unknown)) return file;
            }
        }

        std::string Keep(const std::string& name, const std::string& path, const std::filesystem::path& part) {
            std::scoped_lock guard(lock);
            const std::string file = FreeName(name, path);
            std::filesystem::rename(part, Folder() / file);
            Saved()[path] = file;
            std::ofstream(Folder() / kIndex, std::ios::trunc) << nlohmann::json(Saved()).dump(1, ' ', false, nlohmann::json::error_handler_t::replace);
            return std::string(kFolder) + "/" + file;
        }

        void Download(const std::string& name, const std::string& path, int number) {
            const std::filesystem::path part = Folder() / ("download-" + std::to_string(number) + ".part");
            std::error_code ignored;
            try {
                std::filesystem::create_directories(Folder());
                Net::Save(kSite, path, part, kBiggest);
                if (!IsSound(part)) throw std::runtime_error("This sound is broken on the website");
                const std::string file = Keep(name, path, part);
                SoundBoard::Reload();
                bool wanted = false;
                {
                    std::scoped_lock guard(lock);
                    state.loading.erase(path);
                    wanted = state.wanted == path;
                }
                if (wanted) SoundBoard::Play(file, 0.0);
                return;
            } catch (const Net::Refused& refused) {
                Runtime::Notify(kTitle, refused.code == kMissing ? "This sound is gone from the website" : refused.what());
            } catch (const std::exception& error) {
                Runtime::Notify(kTitle, error.what());
            }
            std::filesystem::remove(part, ignored);
            std::scoped_lock guard(lock);
            state.loading.erase(path);
        }

        void Add(std::vector<Sound> found) {
            for (Sound& sound : found) {
                const bool known = std::any_of(state.view.sounds.begin(), state.view.sounds.end(), [&](const Sound& other) { return other.path == sound.path; });
                if (!known) state.view.sounds.push_back(std::move(sound));
            }
        }

        void Fetch(int ticket, const std::string& search, int page) {
            std::vector<Sound> found;
            std::string problem;
            try {
                found = Read(Net::Get(kSite, Address(search, page)));
            } catch (const Net::Refused& refused) {
                if (refused.code != kMissing) problem = refused.what();
            } catch (const std::exception& error) {
                problem = error.what();
            }
            std::scoped_lock guard(lock);
            if (ticket != state.ticket) return;
            state.view.loading = false;
            state.view.problem = problem;
            if (!problem.empty()) return;
            state.page = page;
            state.view.more = !found.empty();
            Add(std::move(found));
        }

        void Next() {
            if (state.view.loading || !state.view.more) return;
            state.view.loading = true;
            state.view.problem.clear();
            std::thread(Fetch, state.ticket, state.view.search, state.page + 1).detach();
        }
    }

    std::vector<Sound> Read(const std::string& page) {
        constexpr std::string_view start = "play('";
        constexpr std::string_view link = "class=\"instant-link";
        std::vector<Sound> sounds;
        for (std::size_t at = page.find(start); at != std::string::npos;) {
            const std::size_t from = at + start.size();
            at = page.find(start, from);
            const std::string_view part = std::string_view(page).substr(from, at == std::string::npos ? at : at - from);
            const std::string path(part.substr(0, part.find('\'')));
            const std::size_t label = part.find(link);
            const std::size_t open = label == std::string_view::npos ? label : part.find('>', label);
            const std::size_t close = open == std::string_view::npos ? open : part.find('<', open);
            if (close == std::string_view::npos || !path.starts_with(kSounds) || path.find("..") != std::string::npos || !Playable(path)) continue;
            std::string name = Clean(Decode(part.substr(open + 1, close - open - 1)));
            if (name.empty()) name = Clean(path.substr(kSounds.size(), path.rfind('.') - kSounds.size()));
            sounds.push_back({name.empty() ? "Sound" : name, Encode(path, "/-_.~%()+,!@=&;$'*:")});
        }
        return sounds;
    }

    std::string Address(const std::string& search, int page) {
        const std::string number = page > 1 ? "page=" + std::to_string(page) : "";
        if (search.empty()) return "/en/index/us/" + (number.empty() ? "" : "?" + number);
        return "/en/search/?name=" + Encode(search, "-_.~") + (number.empty() ? "" : "&" + number);
    }

    View Look() {
        std::scoped_lock guard(lock);
        View view = state.view;
        for (Sound& sound : view.sounds) {
            sound.file = SavedFile(sound.path);
            sound.loading = state.loading.contains(sound.path);
        }
        return view;
    }

    void Open() {
        std::scoped_lock guard(lock);
        if (state.page == 0 && state.view.problem.empty()) Next();
    }

    void More() {
        std::scoped_lock guard(lock);
        Next();
    }

    void Search(const std::string& words) {
        std::scoped_lock guard(lock);
        ++state.ticket;
        state.page = 0;
        state.view = {};
        state.view.search = words.substr(std::min(words.find_first_not_of(' '), words.size()));
        Next();
    }

    void Press(const std::string& path) {
        static int number = 0;
        std::string file;
        {
            std::scoped_lock guard(lock);
            file = SavedFile(path);
            std::error_code unknown;
            if (!file.empty() && !std::filesystem::exists(SoundBoard::Folder() / file, unknown)) {
                Saved().erase(path);
                file.clear();
            }
            if (file.empty()) {
                const auto sound = std::find_if(state.view.sounds.begin(), state.view.sounds.end(), [&](const Sound& entry) { return entry.path == path; });
                if (sound == state.view.sounds.end()) return;
                if (!state.loading.contains(path)) {
                    if (state.loading.size() >= kAtOnce) return Runtime::Notify(kTitle, "Wait until the other sounds are loaded");
                    state.loading.insert(path);
                    std::thread(Download, sound->name, path, ++number).detach();
                }
                state.wanted = path;
                return;
            }
            state.wanted.clear();
        }
        SoundBoard::Toggle(file);
    }
}
