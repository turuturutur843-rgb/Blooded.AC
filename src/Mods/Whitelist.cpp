#include "Whitelist.hpp"

#include "Blast.hpp"
#include "Categories.hpp"
#include "Cloud.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Fire.hpp"
#include "Game.hpp"
#include "ItemMods.hpp"
#include "Mods.hpp"
#include "Prefabs.hpp"
#include "Projectiles.hpp"
#include "Splash.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace BloodedVR::Whitelist {
    using namespace Game;

    namespace {
        constexpr const char* kKey = "whitelist_target";

        ::Transform* Hand(NetPlayer* other) {
            ::Transform* hand = other ? other->Part("handRight") : nullptr;
            return hand && hand->Alive() ? hand : nullptr;
        }

        bool Aim(NetPlayer*& other, Vector3& position) {
            other = Resolve();
            if (!other) {
                Runtime::Notify("Whitelist", "The selected player is not in this room");
                return false;
            }

            ::Transform* hand = Hand(other);
            if (!hand) {
                Runtime::Notify("Whitelist", "Could not find their right hand");
                return false;
            }

            position = hand->GetPosition() + kUp * 0.18f;
            return true;
        }

        Color PickedTint() {
            const float hue = static_cast<float>(Options::itemHue.Int()) / 255.0f;
            const float saturation = std::clamp(static_cast<float>(Options::itemSaturation.Int()) * 0.01f, 0.3f, 1.0f);
            const float red = std::clamp(std::abs(hue * 6.0f - 3.0f) - 1.0f, 0.0f, 1.0f);
            const float green = std::clamp(2.0f - std::abs(hue * 6.0f - 2.0f), 0.0f, 1.0f);
            const float blue = std::clamp(2.0f - std::abs(hue * 6.0f - 4.0f), 0.0f, 1.0f);
            return Color{
                1.0f - saturation + saturation * red,
                1.0f - saturation + saturation * green,
                1.0f - saturation + saturation * blue,
                1.0f
            };
        }

        void Done(const std::string& what, NetPlayer* other) {
            Runtime::Notify("Whitelist", what + " above " + other->DisplayName() + "'s hand");
        }

        void SpawnItemAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            const std::string& id = Data::items[Options::item.Int()];
            if (!ItemMods::Spawn(id, at, Quaternion())) {
                Runtime::Notify("Whitelist", "Item spawn failed");
                return;
            }
            Done(id, other);
        }

        void SpawnPrefabAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            const std::string& id = Data::prefabs[Options::prefab.Int()];
            if (!Prefabs::Spawn(id, at, Quaternion())) {
                Runtime::Notify("Whitelist", "Prefab spawn failed");
                return;
            }
            Done(id, other);
        }

        void PlayEffectAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            PlayEffect(Data::vfx[Options::vfx.Int()], at, Quaternion());
            Done("Effect", other);
        }

        void FireAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            if (!Fire::Supported()) {
                Runtime::Notify("Whitelist", "Fire is not available in this game version");
                return;
            }
            Fire::Light(at, 1.2f, 5.0f);
            Done("Fire", other);
        }

        void BlastAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            Blast::Out(at, 6.0f, 18.0f);
            Done("Blast", other);
        }

        void SplashAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            Splash::Big(at, 2.0f, 6.0f);
            Done("Splash", other);
        }

        void PuffAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            Cloud::Puff(at, PickedTint());
            Done("Smoke puff", other);
        }

        void BurstAtHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            Cloud::Burst(at, PickedTint());
            Done("Smoke burst", other);
        }

        void ProjectileFromHand() {
            NetPlayer* other;
            Vector3 at;
            if (!Aim(other, at)) return;
            ::Transform* hand = Hand(other);
            const Vector3 forward = hand ? hand->GetForward() : Vector3(0.0f, 0.0f, 1.0f);
            Projectiles::Launch(Options::projectile.Int(), at, forward, Options::projectileSpeed.Float());
            Done("Projectile", other);
        }
    }

    std::string Target() {
        return Config::Note(kKey);
    }

    void SetTarget(const std::string& name) {
        Config::SetNote(kKey, name);
        Runtime::Notify("Whitelist", name.empty() ? "Target cleared" : "Target: " + name);
    }

    NetPlayer* Resolve() {
        const std::string name = Target();
        if (name.empty()) return nullptr;
        for (NetPlayer* other : Mods::OtherPlayers()) {
            if (other && other->DisplayName() == name) return other;
        }
        return nullptr;
    }

    void Register() {
        Registry::AddButton(Category::kWhitelist, "Whitelist Spawn Picked Item At Hand",
                            "Spawns the item picked in Item List above the target's right hand", SpawnItemAtHand);
        Registry::AddButton(Category::kWhitelist, "Whitelist Spawn Picked Prefab At Hand",
                            "Spawns the prefab picked in Prefab List above the target's right hand", SpawnPrefabAtHand);
        Registry::AddButton(Category::kWhitelist, "Whitelist Play Picked Effect At Hand",
                            "Plays the effect picked in Item Settings above the target's right hand", PlayEffectAtHand);
        Registry::AddButton(Category::kWhitelist, "Whitelist Light Fire At Hand",
                            "Lights a small fire above the target's right hand for a few seconds", FireAtHand)
                .supported = Fire::Supported;
        Registry::AddButton(Category::kWhitelist, "Whitelist Blast At Hand",
                            "Pushes nearby objects away from the target's right hand", BlastAtHand);
        Registry::AddButton(Category::kWhitelist, "Whitelist Splash At Hand",
                            "Creates a water splash around the target's right hand", SplashAtHand);
        Registry::AddButton(Category::kWhitelist, "Whitelist Smoke Puff At Hand",
                            "Creates a smoke puff above the target's right hand using Item Settings color", PuffAtHand);
        Registry::AddButton(Category::kWhitelist, "Whitelist Smoke Burst At Hand",
                            "Creates a larger smoke burst above the target's right hand using Item Settings color", BurstAtHand);
        Registry::AddButton(Category::kWhitelist, "Whitelist Fire Projectile From Hand",
                            "Fires the selected projectile from the target's right hand", ProjectileFromHand);
    }
}
