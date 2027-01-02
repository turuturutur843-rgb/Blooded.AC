#pragma once

#include "Game.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace BloodedVR::MenuUsers {
    void Register();
    void Tick();
    void Update(const std::vector<Game::NetPlayer*>& others);
    int Role(Game::NetPlayer* other);
    std::uint32_t NumberOf(Game::NetPlayer* other);
    std::vector<std::pair<std::uint32_t, std::string>> InRoom();
    std::map<std::uint32_t, Game::Vector3> Heads();
    std::string RoomKey();
}
