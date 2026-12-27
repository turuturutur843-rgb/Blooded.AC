#include "RockStudio.hpp"
#include "Core.hpp"\n\n#include <json.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace BloodedVR::Config {
    namespace {
        std::mutex rockNoteLock;
        std::map<std::string, std::string> rockNotes;
        bool rockNotesLoaded = false;

        void LoadRockNotes() {
            if (rockNotesLoaded) return;
            rockNotesLoaded = true;
            std::ifstream stream(Folder() / "rockstudio.json");
            if (!stream) return;
            const auto root = nlohmann::json::parse(stream, nullptr, false);
            if (!root.is_object() || !root.contains("notes") || !root["notes"].is_object()) return;
            for (auto it = root["notes"].begin(); it != root["notes"].end(); ++it) {
                if (it.value().is_string()) rockNotes[it.key()] = it.value().get<std::string>();
            }
        }
    }

    std::string Note(const std::string& key) {
        std::scoped_lock guard(rockNoteLock);
        LoadRockNotes();
        const auto found = rockNotes.find(key);
        return found == rockNotes.end() ? std::string() : found->second;
    }

    void SetNote(const std::string& key, const std::string& value) {
        std::scoped_lock guard(rockNoteLock);
        LoadRockNotes();
        rockNotes[key] = value;
        nlohmann::json root;
        root["notes"] = rockNotes;
        std::error_code error;
        std::filesystem::create_directories(Folder(), error);
        std::ofstream stream(Folder() / "rockstudio.json", std::ios::trunc);
        if (stream) stream << root.dump(2);
    }
}

namespace BloodedVR::RockStudio {
    using namespace Rock;

    namespace {
        constexpr std::size_t kMostModels = 200;
        constexpr std::size_t kLongestText = 60;
        constexpr std::uintmax_t kLargestFile = 64u << 20;
        constexpr const char* kShapeNote = "rock_shape";
        constexpr const char* kTextNote = "rock_text";

        std::mutex lock;
        std::map<std::string, std::filesystem::path> models;
        std::shared_ptr<const Made> made;
        Order wanted;
        int version = 0;
        bool working = false;

        std::filesystem::path Folder() { return Config::Folder() / "Models"; }

        std::string Kind(const std::filesystem::path& file) {
            std::string kind = file.extension().string();
            for (char& letter : kind) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            return kind;
        }

        std::optional<Model> Open(const std::filesystem::path& file) {
            std::error_code error;
            const std::uintmax_t size = std::filesystem::file_size(file, error);
            if (error || size > kLargestFile) return std::nullopt;
            std::ifstream stream(file, std::ios::binary);
            const std::string data((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
            return Kind(file) == ".stl" ? ReadStl(data) : ReadObj(data);
        }

        Blocks FromFile(const Made& next, const std::filesystem::path& file, Rock::Room room) {
            static std::string openName;
            static int openVersion = -1;
            static std::optional<Model> open;
            if (openName != next.order.name || openVersion != next.version) {
                open.reset();
                open = Open(file);
                openName = next.order.name;
                openVersion = next.version;
            }
            return open ? FromModel(*open, room) : Blocks();
        }

        void Build(Made& next, const std::filesystem::path& file) {
            const Order& order = next.order;
            if (order.name == kText) {
                next.blocks = FromText(order.text, order.room, order.thickness, &next.cut);
                if (order.text.empty()) next.problem = "Press Type Text first";
                else if (!next.blocks.Shows()) next.problem = "There is no room for letters here, aim at a bigger rock";
                else if (next.cut) next.problem = "That text is too long for this rock";
            } else {
                const Rock::Room room = order.turn % 2 == 0 ? order.room : Rock::Room{order.room.depth, order.room.height, order.room.width};
                next.blocks = (file.empty() ? FromShape(order.name, room) : FromFile(next, file, room)).Turned(order.turn);
                if (next.blocks.Count() == 0) next.problem = "Can't read that model, save it as .obj or .stl";
                else if (!next.blocks.Shows()) next.problem = "That model is too thin to show in rock";
            }
            if (order.asteroid && next.problem.empty()) {
                Statue statue = Stand(order.asteroid->grid, order.asteroid->facing, next.blocks, order.asteroid->core, order.name != kText);
                next.blocks = std::move(statue.blocks);
                next.box = statue.box;
            }
            next.skin = MakeSkin(next.blocks);
        }

        void Work() {
            for (;;) {
                auto next = std::make_shared<Made>();
                std::filesystem::path file;
                {
                    std::scoped_lock guard(lock);
                    if (made && made->order == wanted && made->version == version) {
                        working = false;
                        return;
                    }
                    next->order = wanted;
                    next->version = version;
                    const auto found = models.find(wanted.name);
                    if (found != models.end()) file = found->second;
                }
                try {
                    Build(*next, file);
                } catch (const std::exception&) {
                    next->problem = "That model is too big";
                }
                std::scoped_lock guard(lock);
                made = std::move(next);
            }
        }
    }

    std::vector<std::string> Names() {
        std::vector<std::string> names{kText};
        names.insert(names.end(), ShapeNames().begin(), ShapeNames().end());
        std::scoped_lock guard(lock);
        for (const auto& [name, file] : models) names.push_back(name);
        return names;
    }

    std::string Picked() {
        const std::string picked = Config::Note(kShapeNote);
        const std::vector<std::string> names = Names();
        return std::find(names.begin(), names.end(), picked) == names.end() ? ShapeNames().front() : picked;
    }

    void Pick(const std::string& name) { Config::SetNote(kShapeNote, name); }

    std::string Text() { return Config::Note(kTextNote); }

    void SetText(const std::string& text) {
        const auto first = text.find_first_not_of(' ');
        const std::string trimmed = first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(' ') + 1 - first).substr(0, kLongestText);
        Config::SetNote(kTextNote, trimmed);
        if (!trimmed.empty()) Pick(kText);
    }

    void Reload() {
        std::error_code error;
        std::filesystem::create_directories(Folder(), error);
        std::map<std::string, std::filesystem::path> found;
        for (std::filesystem::directory_iterator entry(Folder(), error), end; !error && entry != end && found.size() < kMostModels; entry.increment(error)) {
            const std::string kind = Kind(entry->path());
            if (kind == ".obj" || kind == ".stl") found.emplace(entry->path().filename().string(), entry->path());
        }
        std::scoped_lock guard(lock);
        models = std::move(found);
        ++version;
    }

    std::shared_ptr<const Made> Make(const Order& order) {
        std::scoped_lock guard(lock);
        if (made && made->order == order && made->version == version) return made;
        wanted = order;
        if (!working) {
            std::thread(Work).detach();
            working = true;
        }
        return nullptr;
    }
}
