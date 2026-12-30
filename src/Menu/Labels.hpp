#pragma once

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <array>
#include <cstdint>
#include <string>

namespace BloodedVR::Labels {
    void Draw(std::uintptr_t key, const std::string& text, BNM::Structures::Unity::Vector3 position, float size, const std::array<float, 3>& colour);
    void DrawImage(std::uintptr_t key, const std::string& bytes, BNM::Structures::Unity::Vector3 position, float size);
    void DrawCrown(BNM::Structures::Unity::Vector3 position, float size, const std::array<float, 3>& colour);
    void DrawWrench(BNM::Structures::Unity::Vector3 position, float size, const std::array<float, 3>& colour);
    void DrawDrop(BNM::Structures::Unity::Vector3 position, float size, const std::array<float, 3>& colour);
    void Tick();
}
