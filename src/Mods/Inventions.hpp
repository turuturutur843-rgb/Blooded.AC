#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace BloodedVR::Inventions {
    struct RecoveryFile {
        std::string name;
        std::size_t itemCount = 0;
    };

    std::vector<std::string> Names();
    void ShowFolder();
    std::string CaptureRecovery();
    std::vector<RecoveryFile> RecoveryFiles();
    void ShowRecoveryFolder();
    void Recover(const std::string& name);
    void Tick();
    void Spawn(const std::string& name);
    std::string SpawnBuiltIn(const std::string& key);
    std::string SpawnCustom(const std::string& itemID, int count, const std::string& layout);
    std::string SpawnGenerated(const std::string& name, const std::string& rootJson);
}
