#include "Splash.hpp"
#include "Blast.hpp"
#include "Cloud.hpp"
#include "Core.hpp"
#include "Fire.hpp"
#include "Motion.hpp"
#include "Strike.hpp"
#include "WaterPump.hpp"

namespace BloodedVR::Splash {
    using namespace Game;
    using namespace WaterShapes;

    namespace {
        constexpr int kWaterBurst = 161;
        constexpr int kLakeSound = 295;
        constexpr int kWaterSound = 587;
        constexpr double kCrownTime = 0.6;
        constexpr float kPerSecond = 40.0f;
        constexpr float kAtOnce = 12.0f;

        WaterPump::Tap tap;
        Vector3 middle;
        float size = 1.0f;
        double ends = 0.0;
        int index = 0;
    }

    void Big(Vector3 at, float width, float blast) {
        const float range = 2.0f + 3.0f * width;
        middle = at;
        size = width;
        ends = Runtime::Now() + kCrownTime;
        tap.owed = kAtOnce;
        Cloud::Burst(at, Color(0.35f, 0.7f, 1.0f, 0.55f));
        PlayEffect(kWaterBurst, at, Quaternion());
        Cloud::Puff(at + kUp * width, Color(0.5f, 0.8f, 1.0f, 0.45f));
        PlaySound(kLakeSound, at);
        PlaySound(kWaterSound, at);
        Strike::Around(at, range);
        Fire::PutOut(at, at + kUp, range);
        Blast::Out(at, range, blast);
    }

    void Tick() {
        if (Runtime::Now() >= ends || !WaterPump::Ready()) return;
        for (int left = tap.Take(kPerSecond, kAtOnce); left > 0; --left) {
            const float strong = 0.6f + 0.4f * OtherShare(index);
            const Vector3 out = Ring(Share(index++) * 2.0f * kHalfTurn, 1.0f);
            Drop drop{middle + out * (0.3f * size) + kUp * 0.3f, out * (3.0f + size) * strong + kUp * (6.5f * strong), kLongest};
            drop.time = WaterPump::Trace(drop).time;
            WaterPump::Send(drop);
        }
    }
}
