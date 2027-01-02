#pragma once

#include "RoyaleTypes.hpp"

#include <functional>
#include <string>
#include <vector>

namespace BloodedVR::RoyaleWire {
    using Told = std::function<void(bool worked, const std::string& problem)>;

    std::vector<Royale::News> Drain();
    void Receive(const std::string& text);
    void Start(bool everywhere, Told done);
    void Stop(Told done);
    void Ready(const std::string& name, bool throne, Told done);
    void Leave();
    void Jump();
    void Pose(const std::array<int, Royale::kPoseNumbers>& numbers);
    void Shoot(int slot, const std::vector<Royale::Hit>& hits);
    void Open(int chest);
    void Pick(int drop, int slot);
}
