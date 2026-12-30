#include "MomBoss.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Mods.hpp"
#include "Prefabs.hpp"

#include <array>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace BloodedVR::MomBoss {
    using namespace Game;

    namespace {
        BNM::Class ControllerType() {
            static BNM::Class type = Find("MomBossController");
            return type;
        }

        ::Component* Controller() {
            const BNM::Class type = ControllerType();
            if (!type.IsValid()) return nullptr;
            for (UnityObject* object : Objects(type)) {
                auto* boss = reinterpret_cast<::Component*>(object);
                if (boss && boss->Alive()) return boss;
            }
            return nullptr;
        }

        bool HasBossMethod(std::initializer_list<const char*> names) {
            const BNM::Class type = ControllerType();
            if (!type.IsValid()) return false;
            for (const char* name : names) if (type.GetMethod(name, 0).IsValid()) return true;
            return false;
        }

        bool Call(::Component* boss, const char* name) {
            if (!boss || !boss->Alive()) return false;
            BNM::Method<void> method = ControllerType().GetMethod(name, 0);
            if (!method.IsValid()) return false;
            try {
                method[boss]();
                return true;
            } catch (...) {
                return false;
            }
        }

        bool CallFirst(::Component* boss, std::initializer_list<const char*> names) {
            for (const char* name : names) if (Call(boss, name)) return true;
            return false;
        }

        template <typename T>
        bool SetField(BNM::Class type, ::Component* object, const char* name, T value) {
            if (!object || !object->Alive()) return false;
            BNM::Field<T> field = type.GetField(name);
            if (!field.IsValid()) return false;
            try {
                field[static_cast<void*>(object)].Set(value);
                return true;
            } catch (...) {
                return false;
            }
        }

        Vector3 HandPosition(float distance) {
            ::Transform* hand = player ? player->RightHand() : nullptr;
            if (!hand || !hand->Alive()) return player && player->Head() ? player->Head()->GetPosition() : Vector3();
            return hand->GetPosition() + hand->GetForward() * distance;
        }

        Quaternion HandRotation() {
            ::Transform* hand = player ? player->RightHand() : nullptr;
            return hand && hand->Alive() ? hand->GetRotation() : Quaternion();
        }

        bool SpawnAt(Vector3 position, Quaternion rotation) {
            const std::array<const char*, 4> names{
                "MomBossController", "mom_pillow", "item_momboss_box", "MomToyBlockObject"
            };
            for (const char* name : names) {
                if (std::string(name).rfind("item_", 0) == 0) {
                    if (SpawnItem(name, position, rotation)) return true;
                } else if (Prefabs::CanSpawn() && Prefabs::Spawn(name, position, rotation)) {
                    return true;
                }
            }
            return false;
        }

        void SpawnMomBoss() {
            if (SpawnAt(HandPosition(1.2f), HandRotation())) Runtime::Notify("Spawn Mom Boss", "Spawn request sent");
            else Runtime::Notify("Spawn Mom Boss", "No compatible Mom Boss prefab or item was found");
        }

        void SpawnMomAtMe() {
            NetPlayer* local = NetPlayer::Local();
            ::Transform* root = local ? local->GetTransform() : (player ? player->GetTransform() : nullptr);
            if (!root || !root->Alive()) {
                Runtime::Notify("Spawn Mom At Me", "Local player not found");
                return;
            }
            if (SpawnAt(root->GetPosition() + Vector3(0.0f, 0.25f, 0.0f), root->GetRotation())) {
                Runtime::Notify("Spawn Mom At Me", "Spawn request sent");
            } else {
                Runtime::Notify("Spawn Mom At Me", "Could not spawn Mom Boss here");
            }
        }

        void ResetGame() {
            ::Component* boss = Controller();
            if (!boss) {
                Runtime::Notify("Mom Reset Game", "Mom Boss not found");
                return;
            }
            Runtime::Notify("Mom Reset Game", CallFirst(boss, {"ResetGame", "RPC_ResetGame"})
                    ? "Reset request sent" : "Reset method is unavailable");
        }

        void SetEasyMode() {
            ::Component* boss = Controller();
            if (!boss) {
                Runtime::Notify("Mom Easy Mode", "Mom Boss not found");
                return;
            }
            Runtime::Notify("Mom Easy Mode", SetField(ControllerType(), boss, "_isEasyMode", true)
                    ? "Easy mode enabled" : "Easy mode field is unavailable");
        }

        void SetAlwaysWin() {
            ::Component* boss = Controller();
            if (!boss) {
                Runtime::Notify("Mom Always Win", "Mom Boss not found");
                return;
            }
            Runtime::Notify("Mom Always Win", SetField(ControllerType(), boss, "_isAlwaysWinMode", true)
                    ? "Always-win mode enabled" : "Always-win field is unavailable");
        }

        void SetGameMode(const char* title, std::initializer_list<const char*> names) {
            ::Component* boss = Controller();
            if (!boss) {
                Runtime::Notify(title, "Mom Boss not found");
                return;
            }
            Runtime::Notify(title, CallFirst(boss, names) ? "Game mode request sent" : "Game mode method is unavailable");
        }

        int SetHorde(bool enabled) {
            int changed = 0;
            const BNM::Class controllerType = Find("HordeMobController");
            if (controllerType.IsValid()) {
                for (UnityObject* object : Objects(controllerType)) {
                    auto* horde = reinterpret_cast<::Component*>(object);
                    if (!horde || !horde->Alive()) continue;
                    bool touched = false;
                    touched |= SetField(controllerType, horde, "_n_isActive", enabled);
                    touched |= SetField(controllerType, horde, "_n_mobCountToSpawn", enabled ? 64 : 0);
                    touched |= SetField(controllerType, horde, "_ignoreLootDrop", false);
                    if (touched) ++changed;
                }
            }

            const BNM::Class spawnerType = Find("HordeMobSpawner");
            if (spawnerType.IsValid()) {
                for (UnityObject* object : Objects(spawnerType)) {
                    auto* spawner = reinterpret_cast<::Component*>(object);
                    if (!spawner || !spawner->Alive()) continue;
                    bool touched = false;
                    touched |= SetField(spawnerType, spawner, "_enableTest", enabled);
                    touched |= SetField(spawnerType, spawner, "_testAutoWave", enabled);
                    touched |= SetField(spawnerType, spawner, "_autoKillFromThisPlayer", !enabled);
                    if (touched) ++changed;
                }
            }
            return changed;
        }

        void HordeOn() {
            const int count = SetHorde(true);
            Runtime::Notify("Horde On", count ? "Enabled horde controllers and spawners" : "No horde controllers found");
        }

        void HordeOff() {
            const int count = SetHorde(false);
            Runtime::Notify("Horde Off", count ? "Disabled horde controllers and spawners" : "No horde controllers found");
        }

        void SupplyBurst() {
            int supplied = 0;
            ::Component* boss = Controller();
            if (boss) {
                BNM::Method<Il2CppObject*> getSpawner = ControllerType().GetMethod("get_itemSpawner", 0);
                if (getSpawner.IsValid()) {
                    try {
                        Il2CppObject* spawner = getSpawner[boss]();
                        if (spawner) {
                            BNM::Class type(spawner);
                            BNM::Method<void> spawn = type.GetMethod("SpawnSupplyItems", 0);
                            if (spawn.IsValid()) {
                                spawn[spawner]();
                                supplied = 1;
                            }
                        }
                    } catch (...) {}
                }
            }

            if (!supplied) {
                const Vector3 base = HandPosition(1.1f);
                const std::array<const char*, 4> items{
                    "item_arena_pistol", "item_shotgun_ammo", "item_company_ration_heal", "item_rpg_ammo"
                };
                for (std::size_t item = 0; item < items.size(); ++item) {
                    for (int copy = 0; copy < 4; ++copy) {
                        const float side = (static_cast<float>(copy) - 1.5f) * 0.22f;
                        const float forward = static_cast<float>(item) * 0.18f;
                        if (SpawnItem(items[item], base + Vector3(side, 0.15f * copy, forward), Quaternion())) ++supplied;
                    }
                }
            }
            Runtime::Notify("Mom Supply Burst", supplied ? "Supply spawn requested" : "Could not spawn supplies");
        }

        void KillZombies() {
            ::Component* boss = Controller();
            if (!boss) {
                Runtime::Notify("Mom Kill Zombies", "Mom Boss not found");
                return;
            }
            Runtime::Notify("Mom Kill Zombies", Call(boss, "KillAllZombies")
                    ? "Kill-all-zombies request sent" : "KillAllZombies is unavailable");
        }

        void Finish(bool success) {
            ::Component* boss = Controller();
            if (!boss) {
                Runtime::Notify(success ? "Mom Success" : "Mom Death", "Mom Boss not found");
                return;
            }
            const bool worked = success
                    ? CallFirst(boss, {"SetGameSuccessGameState", "TestP2Success"})
                    : CallFirst(boss, {"SetDeathGameState", "SetFatalHitGameState"});
            Runtime::Notify(success ? "Mom Success" : "Mom Death",
                            worked ? "Game-state request sent" : "Game-state method is unavailable");
        }

        bool MoveBoss(::Component* boss, Vector3 position) {
            if (!boss || !boss->Alive()) return false;
            const BNM::Class type = ControllerType();
            static constexpr const char* names[] = {
                "Teleport", "TeleportTo", "SetPosition", "NetworkTeleport", "WarpTo", "RpcTeleport", "RPC_Teleport"
            };
            for (const char* name : names) {
                BNM::Method<void> one = type.GetMethod(name, 1);
                if (one.IsValid()) {
                    try {
                        one[boss](position);
                        return true;
                    } catch (...) {}
                }
                BNM::Method<void> two = type.GetMethod(name, 2);
                if (two.IsValid()) {
                    try {
                        two[boss](position, Quaternion());
                        return true;
                    } catch (...) {}
                }
            }
            ::Transform* transform = boss->GetTransform();
            if (!transform || !transform->Alive()) return false;
            transform->SetPosition(position);
            return true;
        }

        void BossToMe() {
            ::Component* boss = Controller();
            NetPlayer* local = NetPlayer::Local();
            ::Transform* root = local ? local->GetTransform() : nullptr;
            if (!boss) {
                Runtime::Notify("Mom Boss to Me", "Mom Boss not found - spawn her first");
                return;
            }
            if (!root || !root->Alive()) {
                Runtime::Notify("Mom Boss to Me", "Local player not found");
                return;
            }
            if (::GameObject* object = boss->GetGameObject()) object->SetActive(true);
            Runtime::Notify("Mom Boss to Me", MoveBoss(boss, root->GetPosition())
                    ? "Mom Boss teleported to you" : "Could not move Mom Boss");
        }

        struct TeleportAttempt {
            std::unique_ptr<Ref<NetPlayer>> player;
            Vector3 destination;
            double deadline = 0.0;
            double verifyAt = 0.0;
            bool requestedAuthority = false;
            bool issued = false;
        };

        std::vector<TeleportAttempt> teleportAttempts;
        int teleportBatchTotal = 0;
        int teleportBatchMoved = 0;
        int teleportBatchDenied = 0;
        int teleportBatchFailed = 0;

        BNM::Class NetworkObjectType() {
            static BNM::Class type("Fusion", "NetworkObject");
            return type;
        }

        Il2CppObject* NetworkObjectFor(NetPlayer* target) {
            static BNM::Method<Il2CppObject*> getObject =
                    BNM::Class("Fusion", "SimulationBehaviour").GetMethod("get_Object", 0);
            if (!target || !target->Alive() || !getObject.IsValid()) return nullptr;
            try {
                return getObject[target]();
            } catch (...) {
                return nullptr;
            }
        }

        bool HasStateAuthority(Il2CppObject* object) {
            static BNM::Method<bool> method = NetworkObjectType().GetMethod("get_HasStateAuthority", 0);
            if (!object || !method.IsValid()) return false;
            try {
                return method[object]();
            } catch (...) {
                return false;
            }
        }

        bool CanRequestStateAuthority(Il2CppObject* object) {
            static BNM::Field<int> flags = NetworkObjectType().GetField("Flags");
            if (!object || !flags.IsValid()) return false;
            try {
                constexpr int kAllowStateAuthorityOverride = 1 << 19;
                return (flags[static_cast<void*>(object)].Get() & kAllowStateAuthorityOverride) != 0;
            } catch (...) {
                return false;
            }
        }

        bool RequestStateAuthority(Il2CppObject* object) {
            static BNM::Method<bool> method = NetworkObjectType().GetMethod("RequestStateAuthority", 0);
            if (!object || !method.IsValid()) return false;
            try {
                return method[object]();
            } catch (...) {
                return false;
            }
        }

        void ReleaseRequestedAuthority(Il2CppObject* object) {
            static BNM::Method<bool> method = NetworkObjectType().GetMethod("ReleaseStateAuthority", 0);
            if (!object || !method.IsValid()) return;
            try {
                method[object]();
            } catch (...) {}
        }

        bool SendPlayerTeleport(NetPlayer* target, Vector3 destination) {
            static BNM::Method<void> method = NetPlayer::Type().GetMethod("RPC_Teleport", {"position"});
            if (!target || !target->Alive() || !method.IsValid()) return false;
            try {
                method[target](destination);
                return true;
            } catch (...) {
                return false;
            }
        }

        bool PlayerAtPosition(NetPlayer* target, Vector3 destination) {
            if (!target || !target->Alive()) return false;
            for (const char* part : {"body", "avatarRoot", "head"}) {
                ::Transform* transform = target->Part(part);
                if (transform && transform->Alive() &&
                    Vector3::Distance(transform->GetPosition(), destination) <= 4.0f) return true;
            }
            return false;
        }

        void TeleportAllToMomBoss() {
            if (!teleportAttempts.empty()) {
                Runtime::Notify("Teleport All To Mom Boss", "A previous teleport batch is still being checked");
                return;
            }

            ::Component* boss = Controller();
            if (!boss) {
                Runtime::Notify("Teleport All To Mom Boss", "Mom Boss not found - spawn her first");
                return;
            }
            ::Transform* transform = boss->GetTransform();
            if (!transform || !transform->Alive()) {
                Runtime::Notify("Teleport All To Mom Boss", "Mom Boss transform not found");
                return;
            }

            static BNM::Method<Il2CppObject*> getObject =
                    BNM::Class("Fusion", "SimulationBehaviour").GetMethod("get_Object", 0);
            static BNM::Method<void> teleport = NetPlayer::Type().GetMethod("RPC_Teleport", {"position"});
            static BNM::Method<bool> requestAuthority = NetworkObjectType().GetMethod("RequestStateAuthority", 0);
            if (!getObject.IsValid() || !teleport.IsValid() || !requestAuthority.IsValid()) {
                Runtime::Notify("Teleport All To Mom Boss", "Fusion authority or player teleport API is unavailable");
                return;
            }

            const Vector3 destination = transform->GetPosition();
            const double now = Runtime::Now();
            teleportBatchTotal = 0;
            teleportBatchMoved = 0;
            teleportBatchDenied = 0;
            teleportBatchFailed = 0;

            for (NetPlayer* other : Mods::OtherPlayers()) {
                if (!other || !other->Alive() || other->IsMine()) continue;
                ++teleportBatchTotal;

                Il2CppObject* networkObject = NetworkObjectFor(other);
                if (!networkObject) {
                    ++teleportBatchFailed;
                    continue;
                }

                bool requested = false;
                if (!HasStateAuthority(networkObject)) {
                    if (!CanRequestStateAuthority(networkObject) || !RequestStateAuthority(networkObject)) {
                        ++teleportBatchDenied;
                        continue;
                    }
                    requested = true;
                }

                auto handle = std::make_unique<Ref<NetPlayer>>();
                handle->Set(other);
                teleportAttempts.push_back({std::move(handle), destination, now + 5.0, 0.0, requested, false});
            }

            if (teleportAttempts.empty()) {
                if (teleportBatchTotal == 0) {
                    Runtime::Notify("Teleport All To Mom Boss", "No other players found");
                } else {
                    Runtime::Notify("Teleport All To Mom Boss",
                        "0 teleported: state authority was denied for all " +
                        std::to_string(teleportBatchDenied) + " player objects");
                }
                return;
            }

            Runtime::Notify("Teleport All To Mom Boss",
                "Checking network authority for " + std::to_string(teleportAttempts.size()) + " players");
        }
    }

    void Tick() {
        if (teleportAttempts.empty()) return;

        const double now = Runtime::Now();
        for (auto it = teleportAttempts.begin(); it != teleportAttempts.end();) {
            NetPlayer* target = it->player ? it->player->Get() : nullptr;
            if (!target || !target->Alive()) {
                ++teleportBatchFailed;
                it = teleportAttempts.erase(it);
                continue;
            }

            Il2CppObject* networkObject = NetworkObjectFor(target);
            if (!networkObject) {
                ++teleportBatchFailed;
                it = teleportAttempts.erase(it);
                continue;
            }

            if (!it->issued) {
                if (HasStateAuthority(networkObject)) {
                    if (SendPlayerTeleport(target, it->destination)) {
                        it->issued = true;
                        it->verifyAt = now + 1.5;
                    } else {
                        ++teleportBatchFailed;
                        if (it->requestedAuthority) ReleaseRequestedAuthority(networkObject);
                        it = teleportAttempts.erase(it);
                        continue;
                    }
                } else if (now >= it->deadline) {
                    ++teleportBatchDenied;
                    it = teleportAttempts.erase(it);
                    continue;
                }
            } else if (now >= it->verifyAt) {
                if (PlayerAtPosition(target, it->destination)) ++teleportBatchMoved;
                else ++teleportBatchFailed;
                if (it->requestedAuthority) ReleaseRequestedAuthority(networkObject);
                it = teleportAttempts.erase(it);
                continue;
            }

            ++it;
        }

        if (teleportAttempts.empty()) {
            std::string status = std::to_string(teleportBatchMoved) + "/" +
                    std::to_string(teleportBatchTotal) + " players verified at Mom Boss";
            if (teleportBatchDenied) status += "; " + std::to_string(teleportBatchDenied) + " authority requests denied/timed out";
            if (teleportBatchFailed) status += "; " + std::to_string(teleportBatchFailed) + " did not move to the target";
            Runtime::Notify("Teleport All To Mom Boss", status);
        }
    }

    void Register() {
        using namespace Registry;
        const std::string category = Category::kMomBoss;
        AddButton(category, "Spawn Mom Boss", "Spawns the Mom Boss prefab or its related item at your right hand", SpawnMomBoss)
                .supported = [] { return Prefabs::CanSpawn() || HasMethod("PrefabGenerator", "SpawnItem", 5) || HasMethod("PrefabGenerator", "SpawnItem", 4); };
        AddButton(category, "Spawn Mom At Me", "Spawns the Mom Boss at your position", SpawnMomAtMe)
                .supported = [] { return Prefabs::CanSpawn() || HasMethod("PrefabGenerator", "SpawnItem", 5) || HasMethod("PrefabGenerator", "SpawnItem", 4); };
        AddButton(category, "Mom Reset Game", "Calls MomBoss ResetGame, with RPC_ResetGame fallback", ResetGame)
                .supported = [] { return HasBossMethod({"ResetGame", "RPC_ResetGame"}); };
        AddButton(category, "Mom Easy Mode", "Enables the Mom Boss easy-mode field", SetEasyMode)
                .supported = [] { return ControllerType().IsValid() && HasField("MomBossController", "_isEasyMode"); };
        AddButton(category, "Mom Always Win", "Enables the Mom Boss always-win field", SetAlwaysWin)
                .supported = [] { return ControllerType().IsValid() && HasField("MomBossController", "_isAlwaysWinMode"); };
        AddButton(category, "Mom Toy Block", "Changes Mom Boss to Toy Block mode", [] { SetGameMode("Mom Toy Block", {"SetToyBlockGameState", "TestP2ToyBlock"}); })
                .supported = [] { return HasBossMethod({"SetToyBlockGameState", "TestP2ToyBlock"}); };
        AddButton(category, "Mom Simon Says", "Changes Mom Boss to Simon Says mode", [] { SetGameMode("Mom Simon Says", {"SetSimonSaysGameState", "TestP2SimonSays"}); })
                .supported = [] { return HasBossMethod({"SetSimonSaysGameState", "TestP2SimonSays"}); };
        AddButton(category, "Mom Floor Slap", "Changes Mom Boss to Floor Slap mode", [] { SetGameMode("Mom Floor Slap", {"SetFloorSlappingGameState", "TestP3FloorSlap"}); })
                .supported = [] { return HasBossMethod({"SetFloorSlappingGameState", "TestP3FloorSlap"}); };
        AddButton(category, "Mom Blade Ball", "Changes Mom Boss to Blade Ball mode", [] { SetGameMode("Mom Blade Ball", {"SetBladeBallGameState", "TestP4BladeBall"}); })
                .supported = [] { return HasBossMethod({"SetBladeBallGameState", "TestP4BladeBall"}); };
        AddButton(category, "Mom Summon Zombies", "Summons Mom Boss zombies", [] { SetGameMode("Mom Summon Zombies", {"SummonZombies", "SetSummonZombiesP3GameState"}); })
                .supported = [] { return HasBossMethod({"SummonZombies", "SetSummonZombiesP3GameState"}); };
        AddButton(category, "Mom Supply Burst", "Requests Mom Boss supply items, with a local spawn fallback", SupplyBurst)
                .supported = [] { return HasBossMethod({"get_itemSpawner"}) || HasMethod("PrefabGenerator", "SpawnItem", 5) || HasMethod("PrefabGenerator", "SpawnItem", 4); };
        AddButton(category, "Horde On", "Activates horde controllers and test wave spawners", HordeOn)
                .supported = [] { return HasField("HordeMobController", "_n_isActive") || HasField("HordeMobSpawner", "_enableTest"); };
        AddButton(category, "Horde Off", "Disables horde controllers and test wave spawners", HordeOff)
                .supported = [] { return HasField("HordeMobController", "_n_isActive") || HasField("HordeMobSpawner", "_enableTest"); };
        AddButton(category, "Mom Kill Zombies", "Calls Mom Boss KillAllZombies", KillZombies)
                .supported = [] { return HasBossMethod({"KillAllZombies"}); };
        AddButton(category, "Mom Success", "Forces the Mom Boss success game state", [] { Finish(true); })
                .supported = [] { return HasBossMethod({"SetGameSuccessGameState", "TestP2Success"}); };
        AddButton(category, "Mom Death", "Forces the Mom Boss death game state", [] { Finish(false); })
                .supported = [] { return HasBossMethod({"SetDeathGameState", "SetFatalHitGameState"}); };
        AddButton(category, "Mom Boss to Me", "Teleports Mom Boss to your current position", BossToMe)
                .supported = [] { return ControllerType().IsValid() && NetPlayer::Type().IsValid(); };
        AddButton(category, "Teleport All To Mom Boss", "Requests Fusion state authority, then teleports and verifies each player at Mom Boss", TeleportAllToMomBoss)
                .supported = [] {
                    return ControllerType().IsValid() &&
                           NetPlayer::Type().GetMethod("RPC_Teleport", {"position"}).IsValid() &&
                           BNM::Class("Fusion", "SimulationBehaviour").GetMethod("get_Object", 0).IsValid() &&
                           NetworkObjectType().GetMethod("get_HasStateAuthority", 0).IsValid() &&
                           NetworkObjectType().GetMethod("RequestStateAuthority", 0).IsValid();
                };
    }
}
