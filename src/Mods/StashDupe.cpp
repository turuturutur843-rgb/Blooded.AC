#include "StashDupe.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Hook.hpp"

#include <algorithm>
#include <atomic>
#include <iterator>
#include <stdexcept>

namespace BloodedVR::StashDupe {
    using namespace Game;

    namespace {
        constexpr int kDupeAmounts[] = {2, 3, 5, 10, 20, 50};
        std::atomic<bool> active{false};
        void (*originalEjectItem)(void*, void*) = nullptr;

        void EjectItem(void* self, void* method) {
            if (!originalEjectItem) return;
            const int amount = active.load()
                    ? kDupeAmounts[std::clamp(Options::stashDupeAmount.Int(), 0, static_cast<int>(std::size(kDupeAmounts)) - 1)]
                    : 1;
            for (int i = 0; i < amount; ++i) originalEjectItem(self, method);
        }

        void Enable() {
            static bool installed = false;
            if (!installed) {
                Hook("StashMachineTrashChuteView", "EjectItem", 0, EjectItem, originalEjectItem);
                if (!originalEjectItem) throw std::runtime_error("the stash eject method could not be hooked");
                installed = true;
            }
            active = true;
        }

        bool Supported() {
            return HasMethod("StashMachineTrashChuteView", "EjectItem", 0);
        }
    }

    void Register() {
        Registry::AddToggle(Category::kBags, "Stash Dupe",
                            "Repeats the stash trash-chute eject action using the selected amount",
                            {}, Enable, [] { active = false; })
                .supported = Supported;
    }
}
