#pragma once

#include "Game.hpp"

#include <cstdint>
#include <list>

namespace BloodedVR::NetObject {
    bool Supported();
    std::uint32_t Id(::Component* part);
    ::Component* Find(std::uint32_t id);

    class Veil {
    public:
        void Keep(::Component* object, double now);
        void Lift();

    private:
        std::list<Game::Ref<::Renderer>> hidden;
        double next = 0.0;
    };
}
