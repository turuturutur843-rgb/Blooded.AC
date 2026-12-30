#include "Cloud.hpp"
#include "Core.hpp"
#include "Others.hpp"

namespace BloodedVR::Cloud {
    using namespace Game;

    namespace {
        constexpr double kRest = 3.0;
        constexpr float kFarBelow = -500.0f;
        constexpr float kFace = 4.0f;
        constexpr int kSoftPuff = 68;

        struct Kind {
            int id;
            int copies;
            double last = 0.0;
            bool tinted = false;
            int owed = 0;
        };

        Kind puff{203, 3};
        Kind burst{202, 1};

        void Show(Kind& kind, Vector3 position, Color tint) {
            if (Vector3::Distance(position, player->Head()->GetPosition()) < kFace || Others::Nearest(position) < kFace) {
                PlayEffect(kSoftPuff, position, Quaternion());
                return;
            }
            kind.last = Runtime::Now();
            kind.tinted = true;
            kind.owed = 0;
            PlayEffect(kind.id, position, Quaternion(), tint);
        }

        void Clean(Kind& kind) {
            if (kind.tinted && Runtime::Now() - kind.last > kRest) {
                kind.tinted = false;
                kind.owed = kind.copies;
            }
            if (kind.owed == 0 || !EffectsFree()) return;
            --kind.owed;
            PlayEffect(kind.id, Vector3(0.0f, kFarBelow, 0.0f), Quaternion(), Color(1.0f, 1.0f, 1.0f, 1.0f));
        }
    }

    void Puff(Vector3 position, Color tint) { Show(puff, position, tint); }
    void Burst(Vector3 position, Color tint) { Show(burst, position, tint); }

    void Tick() {
        Clean(puff);
        Clean(burst);
    }
}
