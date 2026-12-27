#pragma once

#include <cstdint>

namespace BloodedVR::Rig {
    bool Active();
    bool Sent(std::uint8_t* data);
    void Change(std::uint8_t* data);
    void Register();
}
