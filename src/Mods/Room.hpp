#pragma once

#include <string>

namespace BloodedVR::Room {
    inline constexpr const char* kMenuCode = "BLOODEDAC";

    std::string Clean(const std::string& code);
    std::string Code();
    std::string Last();
    void Join(const std::string& code);
    void Register();
    void Tick();
}
