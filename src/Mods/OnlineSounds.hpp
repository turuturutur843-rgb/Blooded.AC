#pragma once

#include <string>
#include <vector>

namespace BloodedVR::OnlineSounds {
    struct Sound {
        std::string name;
        std::string path;
        std::string file;
        bool loading = false;
    };

    struct View {
        std::vector<Sound> sounds;
        std::string search;
        std::string problem;
        bool loading = false;
        bool more = true;
    };

    std::vector<Sound> Read(const std::string& page);
    std::string Address(const std::string& search, int page);

    View Look();
    void Open();
    void More();
    void Search(const std::string& words);
    void Press(const std::string& path);
}
