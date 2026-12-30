#include "ItemLock.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "GrabLock.hpp"
#include "Prefabs.hpp"
#include "Weapons.hpp"

#include <algorithm>
#include <list>
#include <unordered_set>

namespace BloodedVR::ItemLock {
    using namespace Game;

    namespace {
        constexpr float kSeconds = 60.0f;
        constexpr double kRenew = 40.0;
        constexpr double kSettle = 1.0;
        constexpr double kRetry = 2.0;
        constexpr double kArrival = 3.0;
        constexpr double kHandsGap = 0.25;
        constexpr double kSpawnedGap = 1.0;
        constexpr double kSendGap = 0.1;

        struct Kept {
            Ref<::Component> item;
            double due = 0.0;
            bool locked = false;
            bool picked = false;
        };

        std::list<Kept> kept;
        std::list<Ref<::Component>> shared;
        Mod* mod = nullptr;
        std::size_t players = 0;
        double nextHands = 0.0;
        double nextSpawned = 0.0;
        double nextSend = 0.0;

        bool On() { return mod && mod->enabled.load(); }

        std::list<Kept>::iterator Forget(std::list<Kept>::iterator entry) {
            entry->item.Set(nullptr);
            return kept.erase(entry);
        }

        void Prune() {
            for (auto entry = kept.begin(); entry != kept.end();) entry = entry->item.Get() ? std::next(entry) : Forget(entry);
            for (auto entry = shared.begin(); entry != shared.end();) {
                if (entry->Get()) {
                    ++entry;
                    continue;
                }
                entry->Set(nullptr);
                entry = shared.erase(entry);
            }
        }

        void Look(double now) {
            const bool hands = now >= nextHands;
            const bool spawned = now >= nextSpawned;
            if (!hands && !spawned) return;
            Prune();
            std::unordered_set<::Component*> known;
            for (const Kept& entry : kept) known.insert(entry.item.Get());
            for (const auto& entry : shared) known.insert(entry.Get());
            const auto add = [&](::Component* object, bool picked) {
                ::Component* item = GrabLock::Lockable(object);
                if (!item || !known.insert(item).second) return;
                Kept& entry = kept.emplace_back();
                entry.item.Set(item);
                entry.due = now + kSettle;
                entry.picked = picked;
            };
            if (hands) {
                nextHands = now + kHandsGap;
                if (Weapons::CanSeeHeldItems()) for (const bool left : {true, false}) add(Weapons::HeldItem(left), true);
            }
            if (spawned) {
                nextSpawned = now + kSpawnedGap;
                for (::Component* object : Prefabs::Tracked()) add(object, false);
            }
        }

        void Send(::Component* item, float seconds, double now) {
            GrabLock::Lock(item, seconds);
            nextSend = now + kSendGap;
        }

        void LockNext(double now) {
            const auto next = std::min_element(kept.begin(), kept.end(), [](const Kept& left, const Kept& right) { return left.due < right.due; });
            if (next == kept.end() || now < next->due) return;
            ::Component* item = next->item.Get();
            if (!item || (next->picked && !Prefabs::Mine(item))) {
                Forget(next);
                return;
            }
            next->due = now + kRetry;
            if (!Prefabs::Mine(item) || GrabLock::UsedByGame(item)) return;
            Send(item, kSeconds, now);
            next->locked = true;
            next->due = now + kRenew;
        }

        void UnlockNext(double now) {
            while (!kept.empty()) {
                const auto next = kept.begin();
                ::Component* item = next->item.Get();
                const bool unlock = next->locked && item && Prefabs::Mine(item) && !GrabLock::UsedByGame(item);
                if (unlock) Send(item, 0.0f, now);
                Forget(next);
                if (unlock) return;
            }
        }
    }

    void Share(::Component* object) {
        ::Component* item = GrabLock::Lockable(object);
        if (!item) return;
        Prune();
        shared.emplace_back().Set(item);
    }

    void Update(std::size_t others) {
        if (others > players) for (Kept& entry : kept) entry.due = std::min(entry.due, Runtime::Now() + kArrival);
        players = others;
    }

    void Tick() {
        if (!On() && kept.empty()) return;
        const double now = Runtime::Now();
        if (On()) Look(now);
        if (now < nextSend) return;
        if (On()) LockNext(now);
        else UnlockNext(now);
    }

    void Register() {
        mod = &Registry::AddToggle(Category::kItems, "Item Lock", "Others can't grab what you spawned or picked up. Things you give away stay free", [] {});
        mod->supported = [] { return GrabLock::Supported() && Prefabs::CanDelete(); };
    }
}
