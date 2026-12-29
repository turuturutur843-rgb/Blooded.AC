#pragma once

#include "Game.hpp"

#include <string>
#include <vector>

namespace BloodedVR::Prefabs {
    bool CanSpawn();
    bool CanDelete();
    bool CanCleanRoom();
    int CleanRoom();
    void Tick();
    ::Component* Spawn(const std::string& name, Game::Vector3 position, Game::Quaternion rotation);
    void Track(Game::Il2CppObject* object);
    std::vector<::Component*> Tracked();
    bool Exists(::Component* object);
    bool Mine(::Component* object);
    void Reclaim(::Component* object);
    void Remove(::Component* object);
    void Register();
}
