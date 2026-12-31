#include "PlayerTools.hpp"

#include "Blast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Fire.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Mods.hpp"
#include "Motion.hpp"
#include "Prefabs.hpp"
#include "Projectiles.hpp"
#include "Splash.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace BloodedVR::PlayerTools {
    using namespace Game;

    namespace {
        Setting* target = nullptr;

        NetPlayer* Resolve() {
            const std::vector<NetPlayer*> people = Mods::OtherPlayers();
            if (!target || people.empty()) return nullptr;
            const int index = std::clamp(target->Int(), 0, static_cast<int>(people.size()) - 1);
            NetPlayer* other = people[index];
            return other && other->Alive() ? other : nullptr;
        }

        ::Transform* Hand(NetPlayer* other) {
            ::Transform* hand = other ? other->Part("handRight") : nullptr;
            return hand && hand->Alive() ? hand : nullptr;
        }

        bool Aim(NetPlayer*& other, Vector3& position) {
            other = Resolve();
            if (!other) {
                Runtime::Notify("Players", "Pick a player who is in this room");
                return false;
            }
            ::Transform* hand = Hand(other);
            if (!hand) {
                Runtime::Notify("Players", "That player's right hand is not available");
                return false;
            }
            position = hand->GetPosition() + kUp * 0.18f;
            return true;
        }

        Color PickedTint() {
            const float hue = static_cast<float>(Options::itemHue.Int()) / 255.0f;
            const float saturation = std::clamp(static_cast<float>(Options::itemSaturation.Int()) * 0.01f, 0.0f, 1.0f);
            const float red = std::clamp(std::abs(hue * 6.0f - 3.0f) - 1.0f, 0.0f, 1.0f);
            const float green = std::clamp(2.0f - std::abs(hue * 6.0f - 2.0f), 0.0f, 1.0f);
            const float blue = std::clamp(2.0f - std::abs(hue * 6.0f - 4.0f), 0.0f, 1.0f);
            return Color(1.0f - saturation + saturation * red,
                         1.0f - saturation + saturation * green,
                         1.0f - saturation + saturation * blue, 1.0f);
        }

        void Done(const std::string& what, NetPlayer* other) {
            Runtime::Notify("Players", what + " placed above " + other->DisplayName() + "'s right hand");
        }

        void ShowTarget() {
            NetPlayer* other = Resolve();
            if (!other) Runtime::Notify("Players", "No player in the selected slot");
            else Runtime::Notify("Players", "Target: " + other->DisplayName());
        }

        void SpawnItemAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at) || Data::items.empty()) return;
            const int index = std::clamp(Options::item.Int(), 0, static_cast<int>(Data::items.size()) - 1);
            const std::string& id = Data::items[index];
            if (!ItemMods::Spawn(id, at, Quaternion())) { Runtime::Notify("Players", "Item spawn failed"); return; }
            Done(id, other);
        }

        void SpawnPrefabAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at) || Data::prefabs.empty()) return;
            const int index = std::clamp(Options::prefab.Int(), 0, static_cast<int>(Data::prefabs.size()) - 1);
            const std::string& id = Data::prefabs[index];
            if (!Prefabs::Spawn(id, at, Quaternion())) { Runtime::Notify("Players", "Prefab spawn failed"); return; }
            Done(id, other);
        }

        void PlayEffectAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at) || Data::vfx.empty()) return;
            const int index = std::clamp(Options::vfx.Int(), 0, static_cast<int>(Data::vfx.size()) - 1);
            PlayEffect(Data::vfx[index], at, Quaternion());
            Done("Effect", other);
        }

        void FireAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at)) return;
            if (!Fire::Supported()) { Runtime::Notify("Players", "Fire is not supported in this game version"); return; }
            Fire::Light(at, 1.2f, 5.0f);
            Done("Fire", other);
        }

        void BlastAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at)) return;
            Blast::Out(at, 6.0f, 18.0f);
            Done("Blast", other);
        }

        void SplashAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at)) return;
            Splash::Big(at, 2.0f, 6.0f);
            Done("Splash", other);
        }

        void PuffAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at)) return;
            Cloud::Puff(at, PickedTint());
            Done("Smoke puff", other);
        }

        void BurstAtHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at)) return;
            Cloud::Burst(at, PickedTint());
            Done("Smoke burst", other);
        }

        void ProjectileFromHand() {
            NetPlayer* other; Vector3 at;
            if (!Aim(other, at)) return;
            ::Transform* hand = Hand(other);
            if (!hand) return;
            Projectiles::Launch(Options::projectile.Int(), at, hand->GetForward(), Options::projectileSpeed.Float());
            Done("Projectile", other);
        }
    }

    void Register() {
        target = &Registry::AddSetting(std::make_unique<Setting>(
                "player_tool_target", "Player Tool Target Slot", "Player", SettingKind::Integer,
                0.0f, 0.0f, 63.0f, 1.0f));
        Registry::AddButton(Category::kPlayers, "Show Player Tool Target", "Shows the player selected in Player Settings", ShowTarget);
        Registry::AddButton(Category::kPlayers, "Spawn Item At Player Hand", "Spawns the item picked in Item Settings above the selected player's right hand", SpawnItemAtHand).supported = ItemMods::CanSpawn;
        Registry::AddButton(Category::kPlayers, "Spawn Prefab At Player Hand", "Spawns the prefab picked in Prefab Settings above the selected player's right hand", SpawnPrefabAtHand).supported = Prefabs::CanSpawn;
        Registry::AddButton(Category::kPlayers, "Play Effect At Player Hand", "Plays the effect picked in Item Settings above the selected player's right hand", PlayEffectAtHand).supported = EffectsFree;
        Registry::AddButton(Category::kPlayers, "Light Fire At Player Hand", "Lights a small fire above the selected player's right hand", FireAtHand).supported = Fire::Supported;
        Registry::AddButton(Category::kPlayers, "Blast At Player Hand", "Creates a blast above the selected player's right hand", BlastAtHand);
        Registry::AddButton(Category::kPlayers, "Splash At Player Hand", "Creates a large water splash above the selected player's right hand", SplashAtHand);
        Registry::AddButton(Category::kPlayers, "Smoke Puff At Player Hand", "Creates a colored smoke puff above the selected player's right hand", PuffAtHand);
        Registry::AddButton(Category::kPlayers, "Smoke Burst At Player Hand", "Creates a colored smoke burst above the selected player's right hand", BurstAtHand);
        Registry::AddButton(Category::kPlayers, "Projectile From Player Hand", "Launches the selected projectile from the selected player's right hand", ProjectileFromHand);
    }
}
