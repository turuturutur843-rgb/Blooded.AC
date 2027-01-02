#pragma once

#include <vector>

struct Component;

namespace BloodedVR::Game {
    struct NetPlayer;
}

namespace BloodedVR::Mods {
    void Register();
    void UpdatePlayers();
    std::vector<::Component*> Creatures();
    bool CanHitMonsters();
    void HitMonster(::Component* mob);
    void TeleportTo(float x, float y, float z);
    std::vector<Game::NetPlayer*> OtherPlayers();
    bool NoclipActive();
}
