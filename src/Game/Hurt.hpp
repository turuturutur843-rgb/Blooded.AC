#pragma once

#include "Game.hpp"

#include <functional>

namespace BloodedVR::Hurt {
    bool Supported();
    bool Active();
    int Damage();
    bool Ready(Game::NetPlayer* who);
    int AtPoint(Game::Vector3 centre, float radius);
    int AlongBeam(Game::Vector3 from, Game::Vector3 to, float radius);
    int Scan(const std::function<bool(Game::NetPlayer*, Game::Vector3)>& inside);
    void One(Game::NetPlayer* who, Game::Vector3 point, Game::Vector3 force);
    bool PushSupported();
    void Push(Game::NetPlayer* who, Game::Vector3 force);
    bool KillSupported();
    void Kill(Game::NetPlayer* who);
    void Clear();
}
