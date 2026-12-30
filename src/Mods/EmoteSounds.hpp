#pragma once

#include <string>
#include <vector>

namespace BloodedVR::EmoteSounds {
    using Names = std::vector<std::string> (*)();

    void Collect(Names emotes);
    void Refresh();
    std::string Find(const std::string& emote);
    void ShowFolder(Names emotes);
}
