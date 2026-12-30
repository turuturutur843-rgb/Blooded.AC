#include "EmoteSounds.hpp"
#include "Core.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <utility>

namespace BloodedVR::EmoteSounds {
    namespace {
        std::vector<std::string> files;

        std::filesystem::path Folder() { return Config::Folder() / "EmoteSounds"; }

        std::string Plain(const std::string& text) {
            std::string plain;
            for (const char c : text) {
                if (c == '&') plain += "and";
                else if (std::isalnum(static_cast<unsigned char>(c))) plain += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            constexpr std::pair<const char*, const char*> kSame[] = {{"getgriddy", "griddy"}, {"therobot", "robot"}, {"therenegade", "renegade"},
                                                                    {"jabbaswitchwaylong", "jabbaswitchway"}};
            for (const auto& [longer, shorter] : kSame) if (plain == longer) return shorter;
            return plain;
        }

        std::string Title(const std::string& file) { return std::filesystem::path(file).stem().string(); }
    }

    void Collect(Names emotes) {
        std::vector<std::string> known;
        std::error_code error;
        for (const std::string& name : SoundBoard::Files(SoundBoard::Folder())) {
            const std::string title = Title(name);
            if (name != title + ".ogg" || title != Plain(title)) continue;
            if (known.empty()) for (const std::string& emote : emotes()) known.push_back(Plain(emote));
            if (std::find(known.begin(), known.end(), title) == known.end()) continue;
            std::filesystem::create_directories(Folder(), error);
            if (!std::filesystem::exists(Folder() / name, error)) std::filesystem::rename(SoundBoard::Folder() / name, Folder() / name, error);
        }
    }

    void Refresh() {
        files.clear();
        for (const std::string& name : SoundBoard::Files(Folder())) files.push_back((Folder() / name).string());
        for (const std::string& name : SoundBoard::Names()) if (name.find('/') == std::string::npos) files.push_back(name);
    }

    std::string Find(const std::string& emote) {
        const std::string wanted = Plain(emote);
        const auto file = std::find_if(files.begin(), files.end(), [&](const std::string& entry) { return Plain(Title(entry)) == wanted; });
        return file == files.end() ? std::string() : *file;
    }

    void ShowFolder(Names emotes) {
        Refresh();
        const std::vector<std::string> all = emotes();
        const auto ready = std::count_if(all.begin(), all.end(), [](const std::string& emote) { return !Find(emote).empty(); });
        Runtime::Notify("Emote Sounds", std::to_string(ready) + " of " + std::to_string(all.size()) + " emotes have one. Add yours to Blooded.AC/EmoteSounds");
    }
}
