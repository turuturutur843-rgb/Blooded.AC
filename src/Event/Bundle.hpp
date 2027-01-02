#pragma once

#include "Game.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace BloodedVR {
    class Bundle {
    public:
        static bool Supported();
        static void Check(::GameObject* made);

        Bundle(const std::filesystem::path& file, std::string words);
        ~Bundle();
        Bundle(const Bundle&) = delete;
        Bundle& operator=(const Bundle&) = delete;

        bool Load();
        std::string Words() const;
        ::GameObject* Make() const;

    private:
        std::string words;
        Game::Pin opening;
        Game::Pin loading;
        Game::Pin reading;
        Game::Ref<::AssetBundle> bundle;
    };

    namespace Shaders {
        int Id(const char* name);
        void Set(int id, const BNM::Structures::Unity::Vector4& value);
    }

    template <typename T>
    std::vector<T*> Children(::GameObject* made, BNM::MonoType* type, Game::Pin& held) {
        using List = BNM::Structures::Mono::Array<T*>;
        static BNM::Method<List*> method = ::GameObject::GetClass().GetMethod("GetComponentsInChildren", {"type", "includeInactive"});
        List* found = method[made](type, true);
        held.Set(found);
        if (!found) return {};
        const auto list = found->ToVector();
        return {list.begin(), list.end()};
    }
}
