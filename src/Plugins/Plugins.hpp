#pragma once

#include <cstddef>
#include <string>
#include <vector>

struct BloodedVRApi;

namespace BloodedVR::Plugins {
    struct Entry {
        std::string file;
        std::string name;
        std::string version;
        std::string author;
        std::string page;
        std::string status;
        bool on = false;
        bool loaded = false;
        bool asking = false;
    };

    void Load();
    void Started();
    std::vector<Entry> All();
    std::vector<std::string> LoadedPages();
    bool IsPage(const std::string& name);
    bool NeedsRestart();
    void Switch(const std::string& file);

    void FillGame(BloodedVRApi& api);
    void EndFrame();
}
