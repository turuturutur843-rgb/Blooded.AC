#include "Holding.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Motion.hpp"

namespace BloodedVR::Holding {
    using namespace Game;

    namespace {
        constexpr int kArenaMode = 1;
        constexpr float kAhead = 0.6f;
        constexpr float kAside = 0.2f;

        Mod* anywhere = nullptr;
        Mod* arena = nullptr;

        void (*oldGrab)(void*, void*, void*, bool, bool, void*) = nullptr;
        void (*oldRemove)(void*, void*) = nullptr;
        void (*oldSave)(void*, void*) = nullptr;

        bool On(const Mod* mod) { return mod && mod->enabled.load(); }

        BNM::Class Killer() {
            static BNM::Class type = Find("ArenaItemKiller");
            return type;
        }

        bool InArena() {
            static BNM::Method<Il2CppObject*> app = Find("App").GetMethod("get_state", 0);
            static BNM::Method<Il2CppObject*> session = Find("AppState").GetMethod("get_netSession", 0);
            static BNM::Method<Il2CppObject*> mode = Find("NetSessionState").GetMethod("get_gameMode", 0);
            if (!app.IsValid() || !session.IsValid() || !mode.IsValid()) return false;
            Il2CppObject* state = app();
            Il2CppObject* net = state ? session[state]() : nullptr;
            Il2CppObject* holder = net ? mode[net]() : nullptr;
            if (!holder) return false;
            BNM::Method<int> value = BNM::Class(holder).GetMethod("get_value", 0);
            return value.IsValid() && value[holder]() == kArenaMode;
        }

        void NewGrab(void* item, void* hand, void* touched, bool sound, bool usual, void* method) {
            static BNM::Field<bool> free = Find("GrabbableObject").GetField("_allowGrabAnywhere");
            if (!On(anywhere) || usual || !free.IsValid()) {
                oldGrab(item, hand, touched, sound, usual, method);
                return;
            }
            const bool before = free[item].Get();
            free[item].Set(true);
            oldGrab(item, hand, touched, sound, usual, method);
            free[item].Set(before);
        }

        void NewRemove(void* killer, void* method) {
            static BNM::Field<::Component*> owner = Killer().GetField("_grabbableItem");
            static BNM::Method<void> bags = Find("GrabbableItem").GetMethod("set_allowAddToBag", 1);
            if (!On(arena) || InArena()) {
                oldRemove(killer, method);
                return;
            }
            ::Component* item = owner[killer].Get();
            if (item && item->Alive()) bags[item](false);
        }

        void NewSave(void* anchor, void* method) {
            static BNM::Method<::Component*> held = Find("AttachedItemAnchor").GetMethod("get_grabbableObject", 0);
            static BNM::Method<void> clear = Find("AttachedItemAnchor").GetMethod("ClearLoadoutSlotState", 0);
            ::Component* item = On(arena) && !InArena() ? held[anchor]() : nullptr;
            ::Component* killer = item && item->Alive() ? item->GetComponentInChildren(Killer().GetMonoType(), true) : nullptr;
            if (killer && killer->Alive()) clear[anchor]();
            else oldSave(anchor, method);
        }

        void Give(const char* id, float side) {
            const Vector3 ahead = Flat(player->Head()->GetForward());
            const Vector3 right{ahead.z, 0.0f, -ahead.x};
            ::Component* gun = ItemMods::Spawn(id, player->Head()->GetPosition() + ahead * kAhead + right * side, Quaternion());
            if (gun) ItemMods::Hold(gun);
        }

        void GiveBoth() {
            Runtime::SetEnabled(*arena, true, true);
            Give("item_arena_pistol", -kAside);
            Give("item_arena_shotgun", kAside);
        }

        bool CanKeep() { return oldRemove && oldSave; }
    }

    void Register() {
        using namespace Registry;
        anywhere = &AddToggle(Category::kItems, "Grab Anywhere", "Items stay in your hand right where you grab them", [] {});
        anywhere->supported = [] { return oldGrab && HasField("GrabbableObject", "_allowGrabAnywhere"); };
        arena = &AddToggle(Category::kWeapons, "Arena Guns", "Arena guns don't vanish outside the arena, so you can hold and shoot them", [] {});
        arena->supported = CanKeep;
        AddButton(Category::kWeapons, "Get Arena Guns", "Gives you the arena pistol and the arena shotgun", GiveBoth).supported = [] { return CanKeep() && ItemMods::CanSpawn(); };
    }

    void InstallHooks() {
        const auto grab = Find("GrabbableObject").GetMethod("Grab", {"interactor", "collider", "playSFX", "useDefaultGrab"});
        if (grab.IsValid()) BNM::BasicHook(grab, NewGrab, oldGrab);
        if (!HasField("ArenaItemKiller", "_grabbableItem") || !HasMethod("GrabbableItem", "set_allowAddToBag", 1)) return;
        if (!HasMethod("AttachedItemAnchor", "get_grabbableObject", 0) || !HasMethod("AttachedItemAnchor", "ClearLoadoutSlotState", 0)) return;
        const auto remove = Killer().GetMethod("DespawnIfNecessary", 0);
        const auto save = Find("AttachedItemAnchor").GetMethod("UpdateLoadoutSlotState", 0);
        if (!remove.IsValid() || !save.IsValid()) return;
        BNM::BasicHook(remove, NewRemove, oldRemove);
        BNM::BasicHook(save, NewSave, oldSave);
    }
}
