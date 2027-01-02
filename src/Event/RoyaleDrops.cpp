#include "RoyaleDrops.hpp"
#include "Core.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace BloodedVR::Royale {
    void Drops::Add(const Loot& loot, std::optional<Vector3> from) {
        constexpr float kAbove = 0.3f;
        constexpr float kDeep = 40.0f;
        constexpr float kFloat = 0.42f;
        for (const Drop& drop : loot.drops) {
            Lying& made = lying[drop.id];
            made.drop = drop;
            const std::optional<float> floor = Floor(spot + drop.place + Vector3(0.0f, kAbove, 0.0f), kDeep);
            if (floor) made.drop.place.y = *floor - spot.y + kFloat;
            made.from = from.value_or(drop.place);
            made.age = 0.0f;
        }
        nextLook = 0.0;
    }

    std::optional<Drop> Drops::Take(int id) {
        const auto found = lying.find(id);
        if (found == lying.end()) return std::nullopt;
        const Drop drop = found->second.drop;
        lying.erase(found);
        return drop;
    }

    std::optional<Drop> Drops::Near(Vector3 place, float reach) const {
        constexpr float kSettled = 0.45f;
        std::optional<Drop> nearest;
        for (const auto& [id, one] : lying) {
            const float far = Vector3::Distance(place, one.drop.place);
            if (one.age < kSettled || far >= reach) continue;
            reach = far;
            nearest = one.drop;
        }
        return nearest;
    }

    void Drops::Sort(Vector3 eye) {
        constexpr double kGap = 0.3;
        constexpr std::size_t kMost = 26;
        constexpr float kFar = 60.0f;
        const double now = Runtime::Now();
        if (now < nextLook) return;
        nextLook = now + kGap;
        std::vector<std::pair<float, Lying*>> order;
        for (auto& [id, one] : lying) {
            one.close = false;
            const float far = Vector3::Distance(eye, one.drop.place);
            if (far < kFar) order.emplace_back(far, &one);
        }
        std::sort(order.begin(), order.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
        for (std::size_t i = 0; i < std::min(order.size(), kMost); ++i) order[i].second->close = true;
        for (auto& [id, one] : lying) {
            if (!one.close) one.piece.Clear();
        }
    }

    void Drops::Frame(Vector3 island, Vector3 eye, float time, float seconds) {
        constexpr float kPop = 2.2f;
        constexpr float kArc = 0.5f;
        constexpr float kSpin = 55.0f;
        Sort(eye - island);
        for (auto& [id, one] : lying) {
            one.age += seconds;
            if (!one.close) continue;
            if (!one.piece.Alive() && !armory.Make(one.piece, one.drop.kind, one.drop.rank)) {
                kit.Copy(one.piece, "crate");
                one.piece.Size({0.4f, 0.4f, 0.4f});
            }
            const float part = std::min(one.age * kPop, 1.0f);
            const float ease = 1.0f - (1.0f - part) * (1.0f - part);
            const float phase = static_cast<float>(id % 17) * 0.7f;
            Vector3 place = one.from + (one.drop.place - one.from) * ease;
            place.y += std::sin(part * 3.1415927f) * kArc + 0.04f * std::sin(time * 2.1f + phase);
            one.piece.Put(island + place, Scene::Euler(0.0f, std::fmod(time * kSpin + phase * 60.0f, 360.0f), 0.0f));
        }
    }
}
