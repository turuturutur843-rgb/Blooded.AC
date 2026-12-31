#pragma once

#include "Game.hpp"

#include <string>
#include <utility>
#include <vector>

namespace BloodedVR::MenuUsers {
    void Register();
    void Tick();
    void Update(const std::vector<Game::NetPlayer*>& others);
    int Role(Game::NetPlayer* other);
    std::vector<std::pair<std::uint32_t, std::string>> InRoom();
    std::string RoomKey();
}
