#include "CarItems.hpp"
#include "Cast.hpp"
#include "NetObject.hpp"
#include "Others.hpp"
#include "Prop.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace BloodedVR::CarItems {
    using namespace Game;

    namespace {
        constexpr float kClose = 0.9f;
        constexpr float kWarning = 0.12f;
        constexpr float kMoving = 1.5f;
        constexpr float kAround = 7.0f;

        struct Item {
            Cast::Summon summon;
            NetObject::Veil veil;
            CarParts::Piece piece;
            std::uint32_t id = 0;
        };

        std::vector<std::unique_ptr<Item>> items;

        bool Same(const CarParts::Piece& first, const CarParts::Piece& second) { return std::string_view(first.id) == second.id && first.hue == second.hue && first.strength == second.strength; }

        void Drop(Item& item) {
            item.veil.Lift();
            item.summon.Remove();
            item.id = 0;
        }

        void Fit(const CarParts::Plan& plan) {
            while (items.size() > plan.pieces.size()) {
                Drop(*items.back());
                items.pop_back();
            }
            while (items.size() < plan.pieces.size()) items.push_back(std::make_unique<Item>());
            for (std::size_t i = 0; i < items.size(); ++i) {
                if (items[i]->piece.id[0] && !Same(items[i]->piece, plan.pieces[i])) Drop(*items[i]);
                items[i]->piece = plan.pieces[i];
            }
        }

        Vector3 Aside(Vector3 at, float speed) {
            const float room = kClose + speed * kWarning;
            for (const Vector3& head : Others::Heads()) {
                if (std::hypot(head.x - at.x, head.z - at.z) > room || at.y < head.y - 1.0f - room || at.y > head.y + room) continue;
                return at + Vector3(0.0f, at.y > head.y + 0.2f ? kAside : -kAside, 0.0f);
            }
            return at;
        }
    }

    bool Supported() {
        static const bool supported = Prop::Supported() && NetObject::Supported();
        return supported;
    }

    void Show(const CarParts::Plan& plan, const Scene::Pose& car, float degrees, float speed) {
        Fit(plan);
        const Scene::Matrix place = car.World();
        const double now = Runtime::Now();
        const float pace = std::fabs(speed);
        const bool crowded = Others::Nearest(car.position) < kAround + pace * kWarning;
        for (std::size_t i = 0; i < items.size(); ++i) {
            Item& item = *items[i];
            const CarParts::Piece piece = CarParts::Placed(plan, i, degrees);
            const float size = std::clamp(piece.scale * car.scale, 0.2f, 2.5f);
            Vector3 at = place.Point({piece.at[0], piece.at[1], piece.at[2]});
            if (crowded && i > 0 && (pace > kMoving || piece.rotor)) at = Aside(at, pace);
            if (!item.summon.Have(piece.id, at, piece.hue, piece.strength, size)) {
                item.id = 0;
                continue;
            }
            item.summon.prop.Move(at, car.rotation * Quaternion(piece.turn[0], piece.turn[1], piece.turn[2], piece.turn[3]));
            item.summon.prop.Resize(Prop::SizeFor(size));
            item.veil.Keep(item.summon.prop.object.Get(), now);
            if (item.id == 0) item.id = NetObject::Id(item.summon.prop.object.Get());
        }
    }

    void Remove() {
        for (auto& item : items) Drop(*item);
        items.clear();
    }

    std::vector<std::uint32_t> Ids() {
        std::vector<std::uint32_t> ids;
        if (items.empty() || items.front()->id == 0) return ids;
        for (const auto& item : items) ids.push_back(item->id != 0 ? item->id : items.front()->id);
        return ids;
    }
}
