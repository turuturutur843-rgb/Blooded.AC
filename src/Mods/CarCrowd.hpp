#pragma once

#include "CarNote.hpp"
#include "EngineVoice.hpp"

#include <cstdint>
#include <vector>

namespace BloodedVR::CarCrowd {
    void Share(const CarNote::Look& look, const CarNote::Live& live, const std::vector<std::uint32_t>& items);
    void Quit();
    void Tick();
    EngineVoice::Ear Hear(Scene::Vector3 engine);
    const void* Session();
}
