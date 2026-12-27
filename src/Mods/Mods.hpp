#pragma once

#include <vector>

struct Component;

namespace BloodedVR::Game {
    struct NetPlayer;
}

namespace BloodedVR::Mods {
    void Register();
    void UpdatePlayers();
    void TeleportTo(float x, float y, float z);
    std::vector<::Component*> Creatures();
    std::vector<Game::NetPlayer*> OtherPlayers();
    bool CanHitMonsters();
    void HitMonster(::Component* mob);
    bool NoclipActive();
}
