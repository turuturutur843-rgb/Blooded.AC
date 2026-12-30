#pragma once

#include <string>

namespace BloodedVR::MomBoss {
    void Register();
    bool ApplyRoomTeleport(float x, float y, float z, const std::string& sender);
}
