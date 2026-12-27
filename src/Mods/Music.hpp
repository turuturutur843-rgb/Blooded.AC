#pragma once

#include <string>
#include <vector>

namespace BloodedVR::Music {
    std::vector<std::string> Songs();
    bool Playing(const std::string& song);
    void Toggle(const std::string& song);
    void Reload();
    void Register();
    void Tick();
}
