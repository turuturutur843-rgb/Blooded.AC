#include "ItemProtect.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Weapons.hpp"

#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_set>
#include <vector>

namespace BloodedVR::ItemProtect {
    using namespace Game;

    namespace {
        constexpr int kAllowOverride = 524288;

        struct Entry {
            std::unique_ptr<Ref<::Component>> network;
            int originalFlags = 0;
            bool savedFlags = false;
        };

        std::vector<Entry> guarded;
        std::mutex guardLock;
        std::unordered_set<void*> heldNetworks;
        std::atomic<bool> active{false};
        std::atomic<bool> hookArmed{false};

        bool (*originalRelease)(void*) = nullptr;
        void (*originalReleaseByMessage)(void*, int, bool) = nullptr;

        bool ReleaseHook(void* self) {
            if (active.load()) {
                std::scoped_lock guard(guardLock);
                if (heldNetworks.count(self)) return false;
            }
            return originalRelease ? originalRelease(self) : false;
        }

        BNM::Class NetworkType() {
            static BNM::Class type("Fusion", "NetworkObject");
            return type;
        }

        BNM::Field<int>& FlagsField() {
            static BNM::Field<int> field = NetworkType().GetField("Flags");
            return field;
        }

        BNM::Method<void>& Request() {
            static BNM::Method<void> method = NetworkType().GetMethod("RequestStateAuthority", 0);
            return method;
        }

        BNM::Method<bool>& Ours() {
            static BNM::Method<bool> method = NetworkType().GetMethod("get_HasStateAuthority", 0);
            return method;
        }

        ::Component* NetworkOf(::Component* item) {
            if (!item || !item->Alive() || !NetworkType().IsValid()) return nullptr;
            return item->GetComponentInParent(NetworkType().GetMonoType(), true);
        }

        Entry* Find(::Component* network) {
            for (Entry& entry : guarded) if (entry.network->Get() == network) return &entry;
            return nullptr;
        }

        void Clamp(::Component* network) {
            void* raw = static_cast<void*>(network);
            Entry* entry = Find(network);
            if (!entry) {
                guarded.emplace_back();
                entry = &guarded.back();
                entry->network = std::make_unique<Ref<::Component>>();
                entry->network->Set(network);
                if (FlagsField().IsValid()) {
                    entry->originalFlags = FlagsField()[raw].Get();
                    entry->savedFlags = true;
                }
            }
            if (entry->savedFlags && FlagsField().IsValid()) {
                FlagsField()[raw].Set(entry->originalFlags & ~kAllowOverride);
            }
            if (Ours().IsValid() && Request().IsValid() && !Ours()[network]()) Request()[network]();
        }

        void Release(Entry& entry) {
            ::Component* network = entry.network->Get();
            if (network && entry.savedFlags && FlagsField().IsValid()) {
                FlagsField()[static_cast<void*>(network)].Set(entry.originalFlags);
            }
            entry.network->Set(nullptr);
        }

        void ArmHook() {
            if (hookArmed.load()) return;
            BNM::Class net("Fusion", "NetworkObject");
            if (!net.IsValid()) return;
            auto method = net.GetMethod("ReleaseStateAuthority", 0);
            if (method.IsValid()) BNM::BasicHook(method, &ReleaseHook, originalRelease);
            hookArmed.store(true);
        }

        void Tick() {
            if (!Weapons::CanSeeHeldItems()) return;
            ArmHook();
            ::Component* current[2] = {nullptr, nullptr};
            for (int i = 0; i < 2; ++i) current[i] = NetworkOf(Weapons::HeldItem(i == 0));
            for (::Component* network : current) if (network) Clamp(network);
            for (Entry& entry : guarded) {
                ::Component* network = entry.network->Get();
                if (!network) continue;
                if (network != current[0] && network != current[1]) Release(entry);
            }
            std::erase_if(guarded, [](const Entry& entry) { return entry.network->Get() == nullptr; });
            std::scoped_lock guard(guardLock);
            heldNetworks.clear();
            for (::Component* network : current) if (network) heldNetworks.insert(static_cast<void*>(network));
            active.store(!heldNetworks.empty());
        }

        void Disable() {
            active.store(false);
            {
                std::scoped_lock guard(guardLock);
                heldNetworks.clear();
            }
            for (Entry& entry : guarded) Release(entry);
            guarded.clear();
        }

        bool Supported() {
            return NetworkType().IsValid()
                   && NetworkType().GetMethod("get_HasStateAuthority", 0).IsValid()
                   && NetworkType().GetMethod("ReleaseStateAuthority", 0).IsValid()
                   && Weapons::CanSeeHeldItems();
        }
    }

    void Register() {
        using namespace Registry;
        AddToggle(Category::kSelf, "Item Protection",
                  "Stops other players' Delete Items Gun and Steal Item Gun from touching items you are holding, by refusing network authority transfer",
                  Tick, {}, Disable).supported = Supported;
    }
}
