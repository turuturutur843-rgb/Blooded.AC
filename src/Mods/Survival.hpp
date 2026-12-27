#pragma once

#include <string>

struct Component;

namespace BloodedVR::Survival {
    void Register();
    std::string MobName(::Component* mob);
    std::string Closest();
}
