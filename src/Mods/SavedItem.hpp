#pragma once

#include "Game.hpp"

#include <cstddef>
#include <cstdint>

namespace BloodedVR {
    struct SavedItem {
        template <typename T>
        using Array = BNM::Structures::Mono::Array<T>;
        using Text = BNM::Structures::Mono::String;

        Text* id = nullptr;
        Text* data = nullptr;
        std::int32_t stashPosition = 0;
        Array<SavedItem>* children = nullptr;
        Game::Il2CppObject* stuckChildren = nullptr;
        Array<float>* grabPosition = nullptr;
        Array<float>* grabRotation = nullptr;
        std::int32_t state = 0;
        std::int32_t ammo = 0;
        bool blueprint = false;
        std::int32_t size = 0;
        std::uint8_t hue = 0;
        std::int32_t saturation = 0;
        std::uint8_t jelly = 0;
        Text* customState = nullptr;

        static BNM::Class Type() {
            static BNM::Class type("AnimalCompany.API", "ApiUserLoadoutItem");
            return type;
        }

        static bool Matches() {
            const BNM::Class type = Type();
            return type.IsValid() && static_cast<int>(type.GetClass()->instance_size) - static_cast<int>(sizeof(Game::Il2CppObject)) == static_cast<int>(sizeof(SavedItem));
        }
    };
    static_assert(sizeof(SavedItem) == 0x60 && offsetof(SavedItem, children) == 0x18 && offsetof(SavedItem, ammo) == 0x3c && offsetof(SavedItem, saturation) == 0x4c);
}
