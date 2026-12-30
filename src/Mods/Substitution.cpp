#include "Substitution.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "FigureMoves.hpp"
#include "GrabLock.hpp"
#include "ItemMods.hpp"
#include "Loot.hpp"
#include "Motion.hpp"
#include "Others.hpp"
#include "Pace.hpp"
#include "Prop.hpp"
#include "Strike.hpp"

#include <optional>

namespace BloodedVR::Substitution {
    using namespace Game;

    namespace {
        constexpr const char* kTitle = "Substitution";
        constexpr const char* kLog = "item_wood_log";
        constexpr int kPuff = 68;
        constexpr int kPoof = 628;
        constexpr float kDanger = 2.8f;
        constexpr double kLogStays = 8.0;
        constexpr double kRest = 6.0;

        Ref<::Component> log;
        Pace watch;
        double logEnds = 0.0;
        double rested = 0.0;

        std::optional<Vector3> Spot(Vector3 here) {
            const Vector3 back = Figure::Ahead() * -1.0f;
            const float far = Options::swapFar.Float();
            for (const float share : {1.0f, 0.6f, 0.35f}) {
                for (const float turn : {0.0f, 0.7f, -0.7f, 1.4f, -1.4f, 2.2f, -2.2f, 3.1f}) {
                    const Vector3 way = Spin(kUp, turn) * back;
                    RaycastHit hit;
                    if (FindWall(here, way, hit, far * share + 0.5f)) continue;
                    if (!FindWall(here + way * (far * share), kDown, hit, 4.0f) || hit.normal.y < 0.6f || Others::Nearest(hit.point + kUp) < 1.5f) continue;
                    return hit.point + hit.normal * 0.5f;
                }
            }
            return std::nullopt;
        }

        void DropLog() {
            if (::Component* old = log.Get()) {
                ::Component* item = GrabLock::Lockable(old);
                if (item && !Loot::Attached(item)) Prop::Discard(old);
            }
            log.Set(nullptr);
        }

        void Swap() {
            const Vector3 here = player->Head()->GetPosition();
            const std::optional<Vector3> spot = Spot(here);
            if (!spot) {
                Runtime::Notify(kTitle, "There is no free spot near you");
                return;
            }
            rested = Runtime::Now() + kRest;
            DropLog();
            log.Set(ItemMods::Spawn(kLog, here + kDown * 0.4f, Spin(Figure::Ahead(), 1.5708f)));
            logEnds = Runtime::Now() + kLogStays;
            PlayEffect(kPuff, here + kDown * 0.6f, Quaternion());
            PlaySound(kPoof, here);
            player->Teleport(*spot);
            PlayEffect(kPuff, *spot, Quaternion());
        }
    }

    void Tick() {
        const double now = Runtime::Now();
        if (log.Get() && now >= logEnds) DropLog();
        if (!Options::swapAuto.On() || now < rested || !watch.Due(0.1) || !NetPlayer::Local()) return;
        if (Strike::Nearest(player->Head()->GetPosition(), kDanger)) Swap();
    }

    void Register() {
        Registry::AddButton(Category::kJutsus, kTitle, "Poof, only a wood log is left and you stand somewhere else. It can also do this when a monster gets close", Swap)
                .supported = [] { return ItemMods::CanSpawn() && Loot::Supported(); };
    }
}
