#include "Rain.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Fire.hpp"
#include "Motion.hpp"
#include "Pace.hpp"
#include "Storm.hpp"
#include "WaterPump.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Rain {
    using namespace Game;
    using namespace WaterShapes;

    namespace {
        constexpr float kPerSecond = 40.0f;
        constexpr float kHigh = 7.0f;
        constexpr float kDeep = 20.0f;
        constexpr float kFall = 5.0f;
        constexpr float kLead = 8.0f;
        constexpr float kDry = 0.5f;

        WaterPump::Tap tap;
        Pace cool;
        int index = 0;

        void Fall(Vector3 head) {
            Vector3 lead = Velocity();
            lead.y = 0.0f;
            const float fast = lead.magnitude();
            if (fast > kLead) lead = lead * (kLead / fast);
            const float radius = kDry + (Options::rainSize.Float() - kDry) * std::sqrt(OtherShare(index));
            const Vector3 spot = head + lead * 0.6f + Ring(Share(index++) * 2.0f * kHalfTurn, radius);
            RaycastHit hit;
            const float above = Raycast(spot, kUp, hit, kHigh, WaterPump::Layers()) ? std::max(hit.distance - 0.3f, 0.2f) : kHigh;
            const float below = Raycast(spot, kDown, hit, kDeep, WaterPump::Layers()) ? hit.distance : kDeep;
            const float time = (std::sqrt(kFall * kFall + 2.0f * kGravity * (above + below)) - kFall) / kGravity;
            WaterPump::Send({spot + kUp * above, kDown * kFall, time});
        }

        void Run() {
            const Vector3 head = player->Head()->GetPosition();
            if (WaterPump::Ready()) for (int left = tap.Take(kPerSecond); left > 0; --left) Fall(head);
            if (cool.Due(1.0)) Fire::PutOut(head + kUp * 2.0f, head + kDown * 2.0f, Options::rainSize.Float());
            if (Options::rainSky.On()) Storm::Keep();
            else Storm::Stop();
        }

        void Stop() {
            Storm::Stop();
            WaterPump::Rest();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kAbilities, "Rain", "Rain falls around you for everyone and puts out fires", Run,
                            [] { WaterPump::Ready(); }, Stop).supported = WaterPump::Supported;
    }
}
