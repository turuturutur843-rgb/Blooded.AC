#pragma once

#include <string>
#include <vector>

namespace BloodedVR::Inventions {
    std::vector<std::string> Names();
    void ShowFolder();
    void Spawn(const std::string& name);
    std::string SpawnBuiltIn(const std::string& key);
}
