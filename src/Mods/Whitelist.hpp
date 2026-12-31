#pragma once

#include <string>

namespace BloodedVR::Whitelist {
    void Register();
    std::string Target();
    void SetTarget(const std::string& name);
}
