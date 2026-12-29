#pragma once
#include <string>
namespace BloodedVR::Spectate {
    void Tick();
    void SetEnabled(bool enabled);
    void SpawnItem(const std::string& item);
}
