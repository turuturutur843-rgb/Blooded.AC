#pragma once

#include <string>

namespace BloodedVR::Room {
    inline constexpr const char* kMenuCode = "BLOODED.AC";

    struct Place {
        std::string code;
        int mode = -1;
        std::string version;
        std::string region;
        int players = 0;
        int most = 0;
        bool open = false;
    };

    std::string Clean(const std::string& code);
    std::string Hash(const std::string& text);
    Place Here();
    std::string ModeName(int mode);
    bool JoinExisting(const std::string& code, int mode);
    std::string Code();
    std::string Last();
    void Join(const std::string& code);
    bool Supported();
    void JoinOwn(const std::string& code);
    void JoinPublic();
    void Register();
    void Tick();
}
