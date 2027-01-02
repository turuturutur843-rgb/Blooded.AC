#include "Survival.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Mods.hpp"
#include "Motion.hpp"

#include <cctype>
#include <cmath>
#include <string>

namespace BloodedVR::Survival {
    using namespace Game;

    namespace {
        std::string Direction(Vector3 path) {
            const float across = std::sqrt(path.x * path.x + path.z * path.z);
            if (std::fabs(path.y) > across * 1.5f) return path.y > 0.0f ? "above you" : "below you";
            ::Transform* head = player->Head();
            const float ahead = Vector3::Dot(Flat(head->GetForward()), path);
            const float side = Vector3::Dot(Flat(head->GetRight()), path);
            if (std::fabs(ahead) >= std::fabs(side)) return ahead > 0.0f ? "in front of you" : "behind you";
            return side > 0.0f ? "on your right" : "on your left";
        }
    }

    std::string MobName(::Component* mob) {
        std::string name = mob->GetGameObject()->GetName();
        const std::string special = "Controller_";
        if (const auto at = name.find(special); at != std::string::npos) name.erase(0, at + special.size());
        for (const std::string ending : {"(Clone)", "Controller"}) {
            const auto at = name.find(ending);
            if (at != std::string::npos) name.erase(at);
        }
        std::string words;
        for (const char letter : name) {
            if (std::isupper(static_cast<unsigned char>(letter)) && !words.empty() && std::islower(static_cast<unsigned char>(words.back()))) words += ' ';
            words += letter;
        }
        return words.empty() ? "Monster" : words;
    }

    std::string Closest() {
        const Vector3 here = player->Head()->GetPosition();
        ::Component* closest = nullptr;
        float best = Options::espRange.Float();
        for (::Component* mob : Mods::Creatures()) {
            const float distance = Vector3::Distance(here, mob->GetTransform()->GetPosition());
            if (distance >= best) continue;
            best = distance;
            closest = mob;
        }
        if (!closest) return {};
        return MobName(closest) + " " + std::to_string(static_cast<int>(best)) + " m " + Direction(closest->GetTransform()->GetPosition() - here);
    }

    void Register() {}
}
