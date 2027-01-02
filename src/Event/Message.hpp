#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace BloodedVR::Message {
    enum Scope { kRoom, kEveryone, kUser };

    std::vector<std::string> Names();
    void Send(const std::string& text);
    void SendSaved(const std::string& name);
    void StopAll();
    void Pick(std::uint32_t user);
    std::uint32_t Picked();
    void Frame();
    void Register();
}
