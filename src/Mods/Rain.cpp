#include "Rain.hpp"
#include "Bolt.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Fire.hpp"
#include "Motion.hpp"
#include "Pace.hpp"
#include "Rockets.hpp"
#include "Storm.hpp"
#include "Strike.hpp"
#include "WaterPump.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Rain {
    using namespace Game;
    using namespace WaterShapes;

    namespace {
        constexpr int kFlash = 44;
        constexpr int kThunder = 299;
        constexpr float kPerSecond = 40.0f;
        constexpr float kHigh = 7.0f;
        constexpr float kDeep = 20.0f;
        constexpr float kFall = 5.0f;
        constexpr float kLead = 8.0f;
        constexpr float kDry = 0.5f;
        constexpr float kStrikeRange = 20.0f;
        constexpr double kStrikeGap = 1.2;

        WaterPump::Tap tap;
        Pace cool;
        Pace strike;
        Line bolt;
        double boltEnds = 0.0;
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

        void Lightning(Vector3 head) {
            constexpr float kCloud = 12.0f;
            constexpr double kShown = 0.18;
            const double now = Runtime::Now();
            if (now >= boltEnds) bolt.Hide();
            if (now < strike.next) return;
            ::Component* monster = Strike::Nearest(head, kStrikeRange);
            strike.next = now + (monster ? kStrikeGap : 0.3);
            if (!monster || !Strike::One(monster)) return;
            const Vector3 at = Rockets::Centre(monster);
            PlayEffect(kFlash, at, Quaternion());
            PlaySound(kThunder, at);
            bolt.Draw(Zigzag(at + kUp * kCloud, at, 0.5f, 14), 0.09f, Color(0.75f, 0.9f, 1.0f, 1.0f), false);
            boltEnds = now + kShown;
        }

        void Run() {
            const Vector3 head = player->Head()->GetPosition();
            if (WaterPump::Ready()) for (int left = tap.Take(kPerSecond); left > 0; --left) Fall(head);
            if (cool.Due(1.0)) Fire::PutOut(head + kUp * 2.0f, head + kDown * 2.0f, Options::rainSize.Float());
            if (Options::rainLightning.On()) Lightning(head);
            else bolt.Hide();
            if (Options::rainSky.On()) Storm::Keep();
            else Storm::Stop();
        }

        void Stop() {
            bolt.Hide();
            Storm::Stop();
            WaterPump::Rest();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kAbilities, "Rain", "Rain falls around you for everyone. It puts out fires and lightning strikes monsters", Run,
                            [] { WaterPump::Ready(); }, Stop).supported = WaterPump::Supported;
    }
}
