#include "Plugins.hpp"
#include "Core.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <deque>
#include <dlfcn.h>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>

#include <json.hpp>
#include <bloodedvr_plugin.hpp>

#include <android/log.h>

namespace BloodedVR::Plugins {
    namespace {
        constexpr const char* kTag = "Blooded.AC";
        constexpr const char* kFolder = "Plugins";
        constexpr const char* kCopies = "bloodedvr-plugins";
        constexpr const char* kSaved = "plugins.json";
        constexpr const char* kStarting = "plugin-starting.txt";
        constexpr double kAskTime = 6.0;
        constexpr std::size_t kLongestName = 24;
        constexpr std::size_t kLongestText = 120;
        constexpr std::uintmax_t kLargestFile = 64u << 20;

        struct Trust {
            bool on = false;
            std::string mark;
        };

        struct Plugin {
            Entry entry;
            std::string mark;
            std::string folder;
            BloodedVRApi api{};
            bool startedOn = false;
            double asked = -kAskTime;
        };

        std::mutex lock;
        std::deque<Plugin> plugins;
        std::string stopped;
        bool open = false;

        std::filesystem::path PluginFolder() { return Config::Folder() / kFolder; }

        std::filesystem::path CopyFolder() {
            std::string package;
            std::ifstream stream("/proc/self/cmdline", std::ios::binary);
            std::getline(stream, package, '\0');
            package = package.substr(0, package.find(':'));
            return std::filesystem::path("/data/data") / package / "files" / kCopies;
        }

        std::string Clean(const char* text, std::size_t longest) {
            std::string clean;
            for (; text && *text && clean.size() < longest; ++text) {
                if (*text >= 0x20 && *text < 0x7F) clean += *text;
            }
            const auto first = clean.find_first_not_of(' ');
            return first == std::string::npos ? "" : clean.substr(first, clean.find_last_not_of(' ') + 1 - first);
        }

        std::string Lower(std::string text) {
            for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        }

        bool Same(const std::string& a, const std::string& b) { return Lower(a) == Lower(b); }

        std::string Mark(const std::filesystem::path& path) {
            std::error_code error;
            const std::uintmax_t size = std::filesystem::file_size(path, error);
            if (error || size == 0 || size > kLargestFile) return "";
            std::ifstream file(path, std::ios::binary);
            std::uint64_t sum = 14695981039346656037ull;
            char block[16384];
            while (file.read(block, sizeof block) || file.gcount() > 0) {
                for (std::streamsize i = 0; i < file.gcount(); ++i) sum = (sum ^ static_cast<unsigned char>(block[i])) * 1099511628211ull;
            }
            return std::to_string(size) + "-" + std::to_string(sum);
        }

        std::map<std::string, Trust> ReadTrust() {
            std::map<std::string, Trust> trust;
            std::ifstream stream(Config::Folder() / kSaved);
            if (!stream) return trust;
            const auto root = nlohmann::json::parse(stream, nullptr, false);
            if (!root.is_object()) return trust;
            for (const auto& [file, value] : root.items()) {
                if (!value.is_object()) continue;
                Trust entry;
                if (const auto on = value.find("on"); on != value.end() && on->is_boolean()) entry.on = on->get<bool>();
                if (const auto mark = value.find("file"); mark != value.end() && mark->is_string()) entry.mark = mark->get<std::string>();
                trust[file] = entry;
            }
            return trust;
        }

        void WriteTrust() {
            nlohmann::json root = nlohmann::json::object();
            for (const Plugin& plugin : plugins) root[plugin.entry.file] = {{"on", plugin.entry.on}, {"file", plugin.mark}};
            std::ofstream(Config::Folder() / kSaved) << root.dump(2);
        }

        class Watch {
        public:
            Watch(const Plugin& plugin, const std::string& doing) {
                std::ofstream(Config::Folder() / kStarting) << plugin.entry.file << "\n" << doing << "\n";
            }

            ~Watch() {
                std::error_code error;
                std::filesystem::remove(Config::Folder() / kStarting, error);
            }

            Watch(const Watch&) = delete;
            Watch& operator=(const Watch&) = delete;
        };

        std::pair<std::string, std::string> TakeCrash() {
            const auto path = Config::Folder() / kStarting;
            std::pair<std::string, std::string> crash;
            {
                std::ifstream stream(path);
                std::getline(stream, crash.first);
                std::getline(stream, crash.second);
            }
            std::error_code error;
            std::filesystem::remove(path, error);
            return crash;
        }

        std::function<void()> Wrap(Plugin* plugin, const std::string& doing, BloodedVRCallback call, void* data) {
            if (!call) return {};
            return [plugin, doing, call, data, tried = std::make_shared<bool>(false)] {
                if (*tried) {
                    call(data);
                    return;
                }
                const Watch watch(*plugin, doing);
                call(data);
                *tried = true;
            };
        }

        std::string FreeModName(const Plugin& plugin, const std::string& name) {
            const auto taken = [](const std::string& wanted) {
                const auto& mods = Registry::Mods();
                return std::any_of(mods.begin(), mods.end(), [&](const auto& mod) { return Same(mod->name, wanted); });
            };
            if (!taken(name)) return name;
            const std::string own = name + " (" + plugin.entry.page + ")";
            if (!taken(own)) return own;
            for (int i = 2;; ++i) {
                const std::string next = own + " " + std::to_string(i);
                if (!taken(next)) return next;
            }
        }

        std::string FreePage(const std::string& name) {
            const auto taken = [](const std::string& wanted) {
                for (const char* fixed : {"Main", "Search", "Settings", "Enabled Mods", "Favorite Mods", "Mod Settings", "Themes", "Config", "Credits", "Plugins"}) {
                    if (Same(fixed, wanted)) return true;
                }
                const auto same = [&](const std::string& other) { return Same(other, wanted) || Same(other + " Settings", wanted); };
                const auto& categories = Registry::Categories();
                const auto& groups = Registry::SettingGroups();
                return std::any_of(categories.begin(), categories.end(), same) || std::any_of(groups.begin(), groups.end(), same) ||
                       std::any_of(plugins.begin(), plugins.end(), [&](const Plugin& plugin) { return Same(plugin.entry.page, wanted); });
            };
            if (!taken(name)) return name;
            const std::string own = name + " Plugin";
            if (!taken(own)) return own;
            for (int i = 2;; ++i) {
                const std::string next = own + " " + std::to_string(i);
                if (!taken(next)) return next;
            }
        }

        void* AddToggle(void* owner, const char* name, const char* about, BloodedVRCallback tick, BloodedVRCallback on, BloodedVRCallback off, void* data) {
            auto* plugin = static_cast<Plugin*>(owner);
            const std::string clean = Clean(name, kLongestName);
            if (!open || !plugin || clean.empty()) return nullptr;
            const std::string own = FreeModName(*plugin, clean);
            return &Registry::AddToggle(plugin->entry.page, own, Clean(about, kLongestText), Wrap(plugin, own, tick, data), Wrap(plugin, own, on, data), Wrap(plugin, own, off, data));
        }

        void* AddButton(void* owner, const char* name, const char* about, BloodedVRCallback press, void* data) {
            auto* plugin = static_cast<Plugin*>(owner);
            const std::string clean = Clean(name, kLongestName);
            if (!open || !plugin || !press || clean.empty()) return nullptr;
            const std::string own = FreeModName(*plugin, clean);
            return &Registry::AddButton(plugin->entry.page, own, Clean(about, kLongestText), Wrap(plugin, own, press, data));
        }

        void* AddSetting(void* owner, const char* label, SettingKind kind, float value, float low, float high, float step, std::vector<std::string> options = {}) {
            auto* plugin = static_cast<Plugin*>(owner);
            const std::string clean = Clean(label, kLongestName);
            if (!open || !plugin || clean.empty()) return nullptr;
            for (const float number : {value, low, high, step}) {
                if (!std::isfinite(number)) return nullptr;
            }
            if (low >= high || step <= 0.0f) return nullptr;
            std::string key = "plugin_" + Lower(std::filesystem::path(plugin->entry.file).stem().string()) + "_" + Lower(clean);
            const auto& settings = Registry::Settings();
            if (std::any_of(settings.begin(), settings.end(), [&](const auto& setting) { return setting->key == key; })) return nullptr;
            return &Registry::AddSetting(std::make_unique<Setting>(std::move(key), clean, plugin->entry.page, kind, std::clamp(value, low, high), low, high, step, std::move(options)));
        }

        void* AddSwitch(void* owner, const char* label, int on) { return AddSetting(owner, label, SettingKind::Toggle, on ? 1.0f : 0.0f, 0.0f, 1.0f, 1.0f); }

        void* AddNumber(void* owner, const char* label, float value, float low, float high, float step) {
            const auto whole = [](float number) { return number == std::floor(number); };
            const bool integer = whole(value) && whole(low) && whole(high) && whole(step);
            return AddSetting(owner, label, integer ? SettingKind::Integer : SettingKind::Decimal, value, low, high, step);
        }

        void* AddChoice(void* owner, const char* label, const char* const* options, int count, int picked) {
            std::vector<std::string> list;
            for (int i = 0; options && i < count && i < 100; ++i) list.push_back(Clean(options[i], kLongestName));
            if (list.size() < 2) return nullptr;
            const float last = static_cast<float>(list.size()) - 1.0f;
            return AddSetting(owner, label, SettingKind::Choice, static_cast<float>(picked), 0.0f, last, 1.0f, std::move(list));
        }

        void FillMenu(BloodedVRApi& api) {
            api.addToggle = AddToggle;
            api.addButton = AddButton;
            api.addSwitch = AddSwitch;
            api.addNumber = AddNumber;
            api.addChoice = AddChoice;
            api.getSetting = [](void* setting) { return setting ? static_cast<Setting*>(setting)->Float() : 0.0f; };
            api.setSetting = [](void* setting, float value) {
                if (setting) static_cast<Setting*>(setting)->Set(value);
            };
            api.isOn = [](void* mod) { return mod && static_cast<Mod*>(mod)->enabled.load() ? 1 : 0; };
            api.setOn = [](void* mod, int on) {
                auto* target = static_cast<Mod*>(mod);
                if (target && target->type == ModType::Togglable && target->enabled.load() != (on != 0)) Runtime::SetEnabled(*target, on != 0, false);
            };
            api.notify = [](void* plugin, const char* text) {
                if (plugin) Runtime::Notify(static_cast<Plugin*>(plugin)->entry.name, Clean(text, kLongestText));
            };
            api.log = [](void* plugin, const char* text) {
                if (plugin && text) __android_log_print(ANDROID_LOG_INFO, kTag, "plugin %s: %s", static_cast<Plugin*>(plugin)->entry.file.c_str(), text);
            };
            api.folder = [](void* plugin) -> const char* { return plugin ? static_cast<Plugin*>(plugin)->folder.c_str() : ""; };
            api.now = [] { return Runtime::Now(); };
        }

        std::string Start(Plugin& plugin, const std::filesystem::path& copies) {
            Entry& entry = plugin.entry;
            const auto copy = copies / entry.file;
            std::error_code error;
            std::filesystem::copy_file(PluginFolder() / entry.file, copy, std::filesystem::copy_options::overwrite_existing, error);
            if (error) return "Could not copy it: " + error.message();
            if (Mark(copy) != plugin.mark) return "The file changed while it was copied";
            using std::filesystem::perms;
            std::filesystem::permissions(copy, perms::owner_read | perms::owner_exec, error);

            const Watch watch(plugin, "starting");
            void* library = dlopen(copy.string().c_str(), RTLD_NOW | RTLD_LOCAL);
            if (!library) {
                const char* why = dlerror();
                __android_log_print(ANDROID_LOG_WARN, kTag, "plugin %s: %s", entry.file.c_str(), why ? why : "unknown");
                return "It is not a plugin for this headset";
            }
            auto info = reinterpret_cast<const BloodedVRPluginInfo* (*)()>(dlsym(library, "bloodedvr_plugin_info"));
            auto start = reinterpret_cast<int (*)(const BloodedVRApi*)>(dlsym(library, "bloodedvr_plugin_start"));
            if (!info) info = reinterpret_cast<const BloodedVRPluginInfo* (*)()>(dlsym(library, "silly_plugin_info"));
            if (!start) start = reinterpret_cast<int (*)(const BloodedVRApi*)>(dlsym(library, "silly_plugin_start"));
            const BloodedVRPluginInfo* about = info ? info() : nullptr;
            if (!about || !start) return "It was not made with the Blooded.AC template";
            if (about->api == 0 || about->api > BLOODEDVR_API_VERSION) return "It needs a newer Blooded.AC";
            const std::string name = Clean(about->name, kLongestName);
            if (!name.empty()) entry.name = name;
            entry.version = Clean(about->version, 12);
            entry.author = Clean(about->author, kLongestName);
            entry.page = FreePage(entry.name);
            plugin.folder = (PluginFolder() / std::filesystem::path(entry.file).stem()).string();

            plugin.api.version = BLOODEDVR_API_VERSION;
            plugin.api.size = sizeof(BloodedVRApi);
            plugin.api.plugin = &plugin;
            FillMenu(plugin.api);
            FillGame(plugin.api);
            const bool started = start(&plugin.api) != 0;
            const auto& mods = Registry::Mods();
            entry.loaded = started || std::any_of(mods.begin(), mods.end(), [&](const auto& mod) { return mod->category == entry.page; });
            return started ? "" : "It stopped while it was starting";
        }

        void LoadAll() {
            std::error_code error;
            std::filesystem::create_directories(PluginFolder(), error);
            const auto crash = TakeCrash();
            const auto trust = ReadTrust();

            std::vector<std::filesystem::path> files;
            for (std::filesystem::directory_iterator it(PluginFolder(), error), end; !error && it != end; it.increment(error)) {
                if (it->path().extension() == ".so") files.push_back(it->path());
            }
            std::sort(files.begin(), files.end());

            for (const auto& path : files) {
                Plugin& plugin = plugins.emplace_back();
                plugin.entry.file = path.filename().string();
                plugin.entry.name = Clean(path.stem().string().c_str(), kLongestName);
                plugin.mark = Mark(path);
                const auto known = trust.find(plugin.entry.file);
                if (Clean(plugin.entry.file.c_str(), 200) != plugin.entry.file || plugin.entry.name.empty()) {
                    plugin.entry.status = "Rename the file, use only plain letters and numbers";
                    plugin.mark.clear();
                } else if (plugin.mark.empty()) {
                    plugin.entry.status = "The file is empty or too big";
                } else if (crash.first == plugin.entry.file) {
                    stopped = plugin.entry.name;
                    plugin.entry.status = "Turned off, the game closed while it was on: " + Clean(crash.second.c_str(), kLongestName);
                } else if (known != trust.end() && known->second.on) {
                    plugin.entry.on = known->second.mark == plugin.mark;
                    if (!plugin.entry.on) plugin.entry.status = "The file changed, turn it on again if you trust it";
                }
                plugin.startedOn = plugin.entry.on;
            }

            const auto copies = CopyFolder();
            std::filesystem::remove_all(copies, error);
            WriteTrust();
            if (std::none_of(plugins.begin(), plugins.end(), [](const Plugin& plugin) { return plugin.entry.on; })) return;
            std::filesystem::create_directories(copies, error);
            open = true;
            for (Plugin& plugin : plugins) {
                if (!plugin.entry.on) continue;
                plugin.entry.status = Start(plugin, copies);
                __android_log_print(ANDROID_LOG_INFO, kTag, "plugin %s: %s", plugin.entry.file.c_str(), plugin.entry.loaded ? "loaded" : plugin.entry.status.c_str());
            }
        }
    }

    void Load() {
        std::scoped_lock guard(lock);
        try {
            LoadAll();
        } catch (const std::exception& error) {
            __android_log_print(ANDROID_LOG_WARN, kTag, "plugins: %s", error.what());
        }
        open = false;
    }

    void Started() {
        std::scoped_lock guard(lock);
        if (!stopped.empty()) Runtime::Notify("Plugin turned off", stopped + " closed the game last time");
        const auto loaded = std::count_if(plugins.begin(), plugins.end(), [](const Plugin& plugin) { return plugin.entry.loaded; });
        if (loaded > 0) Runtime::Notify("Plugins", std::to_string(loaded) + (loaded == 1 ? " plugin loaded" : " plugins loaded"));
    }

    std::vector<Entry> All() {
        std::scoped_lock guard(lock);
        const double now = Runtime::Now();
        std::vector<Entry> list;
        for (const Plugin& plugin : plugins) {
            list.push_back(plugin.entry);
            list.back().asking = !plugin.entry.on && now - plugin.asked < kAskTime;
        }
        return list;
    }

    std::vector<std::string> LoadedPages() {
        std::scoped_lock guard(lock);
        std::vector<std::string> pages;
        for (const Plugin& plugin : plugins) {
            if (plugin.entry.loaded) pages.push_back(plugin.entry.page);
        }
        return pages;
    }

    bool IsPage(const std::string& name) {
        std::scoped_lock guard(lock);
        return std::any_of(plugins.begin(), plugins.end(), [&](const Plugin& plugin) { return plugin.entry.loaded && plugin.entry.page == name; });
    }

    bool NeedsRestart() {
        std::scoped_lock guard(lock);
        return std::any_of(plugins.begin(), plugins.end(), [](const Plugin& plugin) { return plugin.entry.on != plugin.startedOn; });
    }

    void Switch(const std::string& file) {
        std::scoped_lock guard(lock);
        const auto found = std::find_if(plugins.begin(), plugins.end(), [&](const Plugin& plugin) { return plugin.entry.file == file; });
        if (found == plugins.end() || found->mark.empty()) return;
        if (found->entry.on) {
            found->entry.on = false;
        } else if (Runtime::Now() - found->asked >= kAskTime) {
            found->asked = Runtime::Now();
            Runtime::Notify("Do you trust it?", "Plugins can do anything the game can. Press again to turn on " + found->entry.name);
            return;
        } else {
            found->asked = -kAskTime;
            found->entry.on = true;
        }
        WriteTrust();
    }
}
