#include "Blast.hpp"
#include "Core.hpp"
#include "Hurt.hpp"
#include "Loot.hpp"
#include "Motion.hpp"
#include "Swarm.hpp"

#include <algorithm>
#include <cstddef>
#include <list>

namespace BloodedVR::Blast {
    using namespace Game;

    namespace {
        constexpr double kTime = 0.8;
        constexpr std::size_t kMostItems = 30;

        struct Burst {
            Swarm items;
            Vector3 from;
            float speed = 0.0f;
            float twist = 0.0f;
            double ends = 0.0;
        };

        std::list<Burst> bursts;
    }

    void Out(Vector3 from, float range, float speed, float twist) {
        if (Hurt::Active()) Hurt::AtPoint(from, range * Options::hurtRadius.Float());
        if (speed <= 0.0f || !Loot::Supported()) return;
        Burst& burst = bursts.emplace_back();
        burst.from = from;
        burst.speed = speed;
        burst.twist = twist;
        burst.ends = Runtime::Now() + kTime;
        burst.items.Collect(from, range, kMostItems);
    }

    void Tick() {
        const double now = Runtime::Now();
        for (Burst& burst : bursts) {
            if (now >= burst.ends) {
                burst.items.Release();
                continue;
            }
            burst.items.Fling([&burst](Vector3 position) {
                Vector3 way = position - burst.from;
                way = way.magnitude() > 0.05f ? Vector3::Normalize(way) : kUp;
                way = way + Vector3::Cross(kUp, way) * burst.twist;
                way.y = std::max(way.y, 0.25f);
                return Swarm::MissPlayers(position, Vector3::Normalize(way) * burst.speed);
            });
        }
        std::erase_if(bursts, [now](const Burst& burst) { return now >= burst.ends; });
    }
}
