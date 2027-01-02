#include "Strike.hpp"
#include "Core.hpp"
#include "Hurt.hpp"
#include "Mods.hpp"
#include "Rockets.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace BloodedVR::Strike {
    using namespace Game;

    namespace {
        constexpr double kGap = 0.3;
        constexpr double kRest = 5.0;
        constexpr int kInRow = 4;

        struct Struck {
            int hits = 0;
            double next = 0.0;
        };

        std::unordered_map<void*, Struck> struck;
    }

    bool Supported() { return Mods::CanHitMonsters() && Rockets::Supported(); }

    bool One(::Component* monster) {
        const double now = Runtime::Now();
        Struck& record = struck[monster];
        if (now < record.next) return false;
        Mods::HitMonster(monster);
        record.next = now + (++record.hits % kInRow == 0 ? kRest : kGap);
        return true;
    }

    int Hit(const std::function<bool(Vector3)>& inside) {
        int count = 0;
        if (Supported()) {
            std::unordered_set<void*> present;
            for (::Component* monster : Mods::Creatures()) {
                present.insert(monster);
                if (Rockets::Living(monster) && inside(Rockets::Centre(monster))) count += One(monster);
            }
            std::erase_if(struck, [&present](const auto& entry) { return !present.contains(entry.first); });
        }
        if (Hurt::Active()) {
            count += Hurt::Scan([&inside](Game::NetPlayer*, Vector3 body) { return inside(body); });
        }
        return count;
    }

    int Around(Vector3 centre, float range) {
        const float widened = range * Options::hurtRadius.Float();
        int count = 0;
        if (Supported()) count += Hit([centre, range](Vector3 position) { return Vector3::Distance(position, centre) < range; });
        if (Hurt::Active()) count += Hurt::AtPoint(centre, widened);
        return count;
    }

    ::Component* Nearest(Vector3 centre, float range) {
        if (!Supported()) return nullptr;
        ::Component* nearest = nullptr;
        for (::Component* monster : Mods::Creatures()) {
            if (!Rockets::Living(monster)) continue;
            const float distance = Vector3::Distance(Rockets::Centre(monster), centre);
            if (distance >= range) continue;
            range = distance;
            nearest = monster;
        }
        return nearest;
    }

    float Away(Vector3 position, Vector3 from, Vector3 to) {
        const Vector3 path = to - from;
        const float length = std::max(path.sqrMagnitude(), 0.0001f);
        const float share = std::clamp(Vector3::Dot(position - from, path) / length, 0.0f, 1.0f);
        return Vector3::Distance(position, from + path * share);
    }
}
