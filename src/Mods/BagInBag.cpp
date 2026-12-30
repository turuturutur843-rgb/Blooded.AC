#include "BagInBag.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Hook.hpp"
#include "SavedItem.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <list>
#include <stdexcept>
#include <string>
#include <vector>

namespace BloodedVR::BagInBag {
    using namespace Game;

    namespace {
        using Contents = SavedItem::Array<SavedItem>;

        constexpr const char* kTitle = "Bags In Bags";
        constexpr std::size_t kMostInside = 30;
        constexpr double kHintGap = 4.0;

        struct alignas(4) Stored {
            std::int16_t key = 0;
            std::int16_t rest[19] = {};
        };
        static_assert(sizeof(Stored) == 0x28);

        struct Kept {
            Ref<::Component> outer;
            Pin contents;
            std::int16_t key = 0;
        };

        std::atomic<bool> on{false};
        std::list<Kept> kept;
        double nextHint = 0.0;

        BNM::Class BagType() {
            static BNM::Class type = Find("BackpackItem");
            return type;
        }

        bool IsBag(const SavedItem& item) { return item.id && item.id->str().starts_with("item_backpack"); }
        std::size_t Count(const Contents* contents) { return contents ? static_cast<std::size_t>(contents->capacity) : 0; }

        void Forget(void* outer, std::int16_t key) {
            for (auto entry = kept.begin(); entry != kept.end();) {
                ::Component* bag = entry->outer.Get();
                entry = !bag || (bag == outer && entry->key == key) ? kept.erase(entry) : std::next(entry);
            }
        }

        void Keep(void* outer, std::int16_t key, Contents* contents) {
            Forget(outer, key);
            Kept& entry = kept.emplace_back();
            entry.outer.Set(static_cast<::Component*>(outer));
            entry.contents.Set(contents);
            entry.key = key;
        }

        Contents* Inside(void* outer, std::int16_t key) {
            for (const Kept& entry : kept) if (entry.key == key && entry.outer.Get() == outer) return static_cast<Contents*>(entry.contents.Get());
            return nullptr;
        }

        bool HoldsBag(::Component* bag) {
            return std::any_of(kept.begin(), kept.end(), [bag](const Kept& entry) { return entry.outer.Get() == bag; });
        }

        void Hint(const char* text) {
            const double now = Runtime::Now();
            if (now < nextHint) return;
            nextHint = now + kHintGap;
            Runtime::Notify(kTitle, text);
        }

        bool (*oldAllowed)(void*, void*) = nullptr;
        bool NewAllowed(void* self, void* method) {
            static BNM::Field<bool> allowed = Find("GrabbableItem").GetField("_allowAddToBag");
            static BNM::Method<bool> open = BagType().GetMethod("get_isOpen", 0);
            if (oldAllowed(self, method)) return true;
            if (!on || !self || !allowed.IsValid() || !open.IsValid()) return false;
            auto flag = allowed[self];
            if (flag.Get()) return false;
            ::Component* bag = static_cast<::Component*>(self)->GetComponentInChildren(BagType().GetMonoType(), true);
            if (!bag || !bag->Alive()) return false;
            if (HoldsBag(bag)) {
                Hint("That bag already has a bag inside");
                return false;
            }
            if (open[bag]()) {
                Hint("Close the small bag first, then drop it in");
                return false;
            }
            flag.Set(true);
            const bool fits = oldAllowed(self, method);
            flag.Set(false);
            return fits;
        }

        Stored (*oldAdd)(void*, SavedItem, void*) = nullptr;
        Stored NewAdd(void* self, SavedItem item, void* method) {
            const Stored stored = oldAdd(self, item, method);
            if (self && Count(item.children) > 1 && IsBag(item)) Keep(self, stored.key, item.children);
            return stored;
        }

        SavedItem (*oldRead)(void*, std::int16_t, void*) = nullptr;
        SavedItem NewRead(void* self, std::int16_t key, void* method) {
            SavedItem item = oldRead(self, key, method);
            if (Contents* contents = Inside(self, key)) item.children = contents;
            return item;
        }

        void (*oldRemove)(void*, std::int16_t, void*) = nullptr;
        void NewRemove(void* self, std::int16_t key, void* method) {
            oldRemove(self, key, method);
            if (!kept.empty()) Forget(self, key);
        }

        void Unpack(SavedItem& saved, bool withContents) {
            const std::size_t count = Count(saved.children);
            const SavedItem* children = count > 0 ? saved.children->GetData() : nullptr;
            if (std::none_of(children, children + count, IsBag)) return;
            std::vector<SavedItem> flat;
            for (std::size_t i = 0; i < count; ++i) if (!IsBag(children[i])) flat.push_back(children[i]);
            for (std::size_t i = 0; withContents && i < count; ++i) {
                if (!IsBag(children[i])) continue;
                const std::size_t inside = Count(children[i].children);
                const SavedItem* items = inside > 0 ? children[i].children->GetData() : nullptr;
                for (std::size_t j = 0; j < inside; ++j) if (!IsBag(items[j])) flat.push_back(items[j]);
            }
            const std::size_t fits = std::min(flat.size(), kMostInside);
            Contents* list = SavedItem::Type().NewArray<SavedItem>(fits);
            if (!list) return;
            std::copy_n(flat.begin(), fits, list->GetData());
            saved.children = list;
        }

        void (*oldSave)(void*, SavedItem*, bool, int, Il2CppObject*, void*) = nullptr;
        void NewSave(void* self, SavedItem* item, bool nested, int depth, Il2CppObject* filter, void* method) {
            oldSave(self, item, nested, depth, filter, method);
            if (item) Unpack(*item, !filter);
        }

        void Enable() {
            static bool installed = false;
            if (!installed) {
                installed = true;
                Hook("GrabbableItem", "get_canAddToBag", 0, NewAllowed, oldAllowed);
                Hook("BackpackItem", "AddItemFromAPIData", 1, NewAdd, oldAdd);
                Hook("BackpackItem", "ToAPIData", 1, NewRead, oldRead);
                Hook("BackpackItem", "RemoveItem", 1, NewRemove, oldRemove);
                Hook("BackpackItem", "HandleSerialize", 4, NewSave, oldSave);
            }
            if (!oldAllowed || !oldAdd || !oldRead || !oldRemove || !oldSave) throw std::runtime_error("the bag code could not be changed");
            on = true;
        }

        bool Supported() {
            return SavedItem::Matches() && HasMethod("GrabbableItem", "get_canAddToBag", 0) && HasMethod("BackpackItem", "AddItemFromAPIData", 1)
                    && HasMethod("BackpackItem", "ToAPIData", 1) && HasMethod("BackpackItem", "RemoveItem", 1) && HasMethod("BackpackItem", "HandleSerialize", 4);
        }
    }

    void Register() {
        Registry::AddToggle(Category::kBags, kTitle, "Lets you drop a closed bag into an open bag. It keeps everything inside until you pour it out", {},
                            Enable, [] { on = false; })
                .supported = Supported;
    }
}
