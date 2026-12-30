#include "Fire.hpp"
#include "Core.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace BloodedVR::Fire {
    using namespace Game;
    using BNM::Types::byte;

    namespace {
        constexpr byte kHarmless = 0;
        constexpr byte kOrdinary = 2;
        constexpr float kSizeSteps = 64.0f;
        constexpr float kMerge = 1.6f;

        struct Source {
            std::uint8_t team;
            std::uint32_t object;
            std::uint32_t behaviour;
            std::int32_t player;
            std::uint8_t flags;
        };
        static_assert(sizeof(Source) == 0x14);

        struct Own {
            Vector3 position;
            double ends = 0.0;
        };

        std::vector<Own> own;

        BNM::Class Type() {
            static BNM::Class type = Find("FireManager");
            return type;
        }

        ::Component* Manager() {
            static BNM::Method<::Component*> instance = Type().GetMethod("get_instance", 0);
            ::Component* manager = instance.IsValid() ? instance() : nullptr;
            return manager && manager->Alive() ? manager : nullptr;
        }

        bool TakenByOthers(::Component* manager, Vector3 position) {
            static BNM::Method<int> near = Type().GetMethod("FindWorldFireNear", 1);
            const double now = Runtime::Now();
            std::erase_if(own, [now](const Own& fire) { return now >= fire.ends; });
            const bool mine = std::any_of(own.begin(), own.end(), [position](const Own& fire) { return Vector3::Distance(fire.position, position) < kMerge; });
            return !mine && (!near.IsValid() || near[manager](position) >= 0);
        }
    }

    bool Supported() {
        return HasMethod("FireManager", "IgniteAt", 6) && HasMethod("FireManager", "get_instance", 0) && HasMethod("FireManager", "FindWorldFireNear", 1)
                && HasMethod("DamageSourceInfo", "get_Null", 0);
    }

    void Light(Vector3 position, float size, float seconds) {
        static BNM::Method<Source> nobody = Find("DamageSourceInfo").GetMethod("get_Null", 0);
        static BNM::Method<void> ignite = Type().GetMethod("IgniteAt", {"position", "source", "damagePerTick", "vfxIndex", "scale", "duration"});
        ::Component* manager = Manager();
        if (!manager || !nobody.IsValid() || !ignite.IsValid() || TakenByOthers(manager, position)) return;
        const byte scale = static_cast<byte>(std::clamp(size * kSizeSteps, 1.0f, 255.0f));
        ignite[manager](position, nobody(), kHarmless, kOrdinary, scale, seconds);
        own.push_back({position, Runtime::Now() + seconds});
    }

    void PutOut(Vector3 from, Vector3 to, float radius) {
        static BNM::Method<void> method = Type().GetMethod("ExtinguishInVolume", 3);
        ::Component* manager = Manager();
        if (manager && method.IsValid()) method[manager](from, to, radius);
    }
}
