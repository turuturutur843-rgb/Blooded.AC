#include "StashDupe.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <algorithm>
#include <atomic>
#include <iterator>
#include <stdexcept>

namespace BloodedVR::StashDupe {
    using namespace Game;

    namespace {
        constexpr int kDupeAmounts[] = {2, 3, 5, 10, 20, 50};
        std::atomic<bool> active{false};
        void (*originalEjectItem)(void*, void*, void*) = nullptr;

        BNM::Class StashType() {
            static BNM::Class type("AnimalCompany.StashMachine", "StashMachineTrashChuteView");
            return type;
        }

        BNM::MethodBase EjectMethod() {
            return StashType().GetMethod("EjectItem", 1);
        }

        void EjectItem(void* self, void* item, void* method) {
            if (!originalEjectItem) return;
            const int amount = active.load()
                    ? kDupeAmounts[std::clamp(Options::stashDupeAmount.Int(), 0, static_cast<int>(std::size(kDupeAmounts)) - 1)]
                    : 1;
            for (int i = 0; i < amount; ++i) originalEjectItem(self, item, method);
        }

        void Enable() {
            const BNM::MethodBase eject = EjectMethod();
            if (!eject.IsValid()) throw std::runtime_error("the stash eject method could not be found");
            if (!originalEjectItem) BNM::BasicHook(eject, EjectItem, originalEjectItem);
            if (!originalEjectItem) throw std::runtime_error("the stash eject method could not be hooked");
            active = true;
        }

        bool Supported() {
            return StashType().IsValid() && EjectMethod().IsValid();
        }
    }

    void Register() {
        Registry::AddToggle(Category::kBags, "Stash Dupe",
                            "Repeats the stash trash-chute eject action using the selected amount",
                            {}, Enable, [] { active = false; })
                .supported = Supported;
    }
}
