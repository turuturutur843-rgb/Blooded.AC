#include "RoyaleFight.hpp"
#include "Core.hpp"
#include "Emotes.hpp"
#include "Motion.hpp"
#include "RoyaleWire.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Royale {
    using namespace Game;

    std::string Fight::Title(const Held& held) const {
        if (held.weapon == kShieldItem) return "Shield";
        if (held.weapon == kHealthItem) return "Health";
        if (!Known(held)) return "";
        const bool ranked = held.rank >= 0 && held.rank < static_cast<int>(match.ranks.size());
        return (ranked ? match.ranks[static_cast<std::size_t>(held.rank)].name + " " : "") + Use(held).name;
    }

    void Fight::Take(const Me& next) {
        const Me old = me;
        me = next;
        for (std::size_t i = 0; i < loads.size(); ++i) {
            if (old.number && old.guns[i] == me.guns[i]) continue;
            loads[i] = {Known(me.guns[i]) ? Use(me.guns[i]).mag : 0, 0.0};
            if (old.number && Known(me.guns[i])) Switch(static_cast<int>(i));
        }
        if (!Known(Gun()) && Known(me.guns[static_cast<std::size_t>(1 - active)])) Switch(1 - active);
    }

    std::optional<Pose> Fight::Barrel() const {
        ::Transform* hand = Armory::Hand(NetPlayer::Local(), left);
        if (!hand || !Known(Gun())) return std::nullopt;
        const Pose grip = armory.Grip(Gun(), left);
        const Quaternion turn = hand->GetRotation();
        const Quaternion aim = turn * grip.rotation;
        return Pose{hand->GetPosition() + Scene::Turn(turn, grip.position) + Scene::Turn(aim, armory.Muzzle(Gun()) * grip.scale), aim, 1.0f};
    }

    void Fight::Switch(int slot) {
        constexpr double kDraw = 0.25;
        active = slot;
        nextShot = Runtime::Now() + kDraw;
        wanted = 0.0;
    }

    void Fight::Reload() {
        Loaded().ready = Runtime::Now() + Use(Gun()).reload;
        if (const std::optional<Pose> barrel = Barrel()) armory.Reload(Gun().weapon, barrel->position);
    }

    void Fight::Shoot(const std::vector<Target>& targets) {
        const std::optional<Pose> barrel = Barrel();
        if (!barrel) return;
        const Weapon& weapon = Use(Gun());
        shots.Fire(active, Gun(), *barrel, player->Head()->GetPosition(), targets);
        nextShot = Runtime::Now() + weapon.gap;
        wanted = 0.0;
        count = (count + 1) % kShotRounds;
        kick = 1.0f;
        Scene::Vibrate(left, weapon.automatic ? 0.35f : 0.7f, weapon.automatic ? 0.04f : 0.08f);
        if (--Loaded().ammo <= 0) Reload();
    }

    void Fight::Reach() {
        constexpr float kChest = 0.65f;
        constexpr float kHand = 0.4f;
        constexpr float kBody = 0.5f;
        constexpr double kAgain = 0.6;
        const double now = Runtime::Now();
        const Vector3 head = player->Head()->GetPosition() - match.spot;
        std::optional<Drop> near;
        for (const bool side : {true, false}) {
            const Vector3 palm = Hand(side)->GetPosition() - match.spot;
            const int chest = field.ChestNear(palm, kChest);
            if (chest >= 0 && now >= nextOpen) {
                nextOpen = now + kAgain;
                RoyaleWire::Open(chest);
                Scene::Vibrate(side, 0.5f, 0.1f);
            }
            if (!near) near = drops.Near(palm, kHand);
        }
        if (!near) near = drops.Near(head - Vector3(0.0f, 0.25f, 0.0f), kBody);
        hint.clear();
        if (!near) return;
        const auto free = [](const Held& held) { return !held.Real() || (held.weapon == 0 && held.rank == 0); };
        bool take = near->kind == kShieldItem ? me.shield < kFull : me.health < kFull;
        if (near->kind < kShieldItem) {
            take = std::any_of(me.guns.begin(), me.guns.end(), free);
            if (!take) {
                hint = "Grip to swap for " + Title({near->kind, near->rank});
                take = input.Pressed(&Buttons::leftGrip) || input.Pressed(&Buttons::rightGrip);
            }
        } else if (!take) hint = near->kind == kShieldItem ? "Your shield is full" : "Your health is full";
        if (!take || now < nextPick) return;
        nextPick = now + kAgain;
        RoyaleWire::Pick(near->id, active);
    }

    void Fight::Tick(const std::vector<Target>& targets, bool able) {
        constexpr double kPatience = 0.18;
        const double now = Runtime::Now();
        left = Options::rightHanded.On();
        emoting = Emotes::Dancing();
        for (std::size_t i = 0; i < loads.size(); ++i) {
            if (loads[i].ready <= 0.0 || now < loads[i].ready) continue;
            loads[i] = {Known(me.guns[i]) ? Use(me.guns[i]).mag : 0, 0.0};
        }
        if (!able) return hint.clear();
        Reach();
        const auto trigger = left ? &Buttons::leftTrigger : &Buttons::rightTrigger;
        const auto other = left ? &Buttons::rightTrigger : &Buttons::leftTrigger;
        const auto grip = left ? &Buttons::leftGrip : &Buttons::rightGrip;
        if (emoting) return;
        if (input.Pressed(other) && Known(me.guns[static_cast<std::size_t>(1 - active)])) {
            Switch(1 - active);
            kit.Play("switch", Hand(left)->GetPosition());
        }
        if (!Known(Gun())) return;
        const Weapon& weapon = Use(Gun());
        if (input.Pressed(trigger)) wanted = now + kPatience;
        if (Loaded().ready > 0.0) {
            if (input.Pressed(trigger)) armory.Empty(Gun().weapon, Hand(left)->GetPosition());
            return;
        }
        const bool early = hint.empty() && input.Pressed(grip) && Loaded().ammo < weapon.mag;
        if (Loaded().ammo <= 0 || early) return Reload();
        if (now >= nextShot && (weapon.automatic ? input.now.*trigger : now < wanted)) Shoot(targets);
    }

    void Fight::Frame(float seconds, bool able) {
        constexpr float kCalm = 9.0f;
        constexpr float kTilt = 8.0f;
        constexpr float kPush = 0.035f;
        constexpr float kDip = 38.0f;
        constexpr float kDotFar = 80.0f;
        constexpr float kDotSize = 0.007f;
        kick = std::max(kick - kCalm * seconds, 0.0f);
        ::Transform* hand = able && !emoting && Known(Gun()) ? Armory::Hand(NetPlayer::Local(), left) : nullptr;
        if (!hand) {
            gun.Show(false);
            dot.Show(false);
            return;
        }
        const Pose grip = armory.Grip(Gun(), left);
        if (!gun.Alive() || carried != Gun() || holding.Get() != hand) {
            gun.Clear();
            if (!armory.Make(gun, Gun().weapon, Gun().rank)) return;
            gun.Hang(hand, grip);
            holding.Set(hand);
            carried = Gun();
        }
        gun.Show(true);
        const Load& load = Loaded();
        const float part = load.ready > 0.0 ? 1.0f - static_cast<float>(std::clamp((load.ready - Runtime::Now()) / Use(Gun()).reload, 0.0, 1.0)) : 0.0f;
        const float dip = std::sin(part * 3.1415927f) * kDip;
        gun.PutLocal(grip.position - Scene::Turn(grip.rotation, {0.0f, 0.0f, kick * kPush}), grip.rotation * Scene::Euler(dip - kick * kTilt, 0.0f, 0.0f));
        const std::optional<Pose> barrel = load.ready > 0.0 ? std::nullopt : Barrel();
        const std::optional<RaycastHit> wall = barrel ? Wall(barrel->position, Scene::Turn(barrel->rotation, {0.0f, 0.0f, 1.0f}), kDotFar) : std::nullopt;
        if (wall && !dot.Alive()) {
            kit.Copy(dot, "puff");
            dot.Dye({1.0f, 0.95f, 0.6f, 0.8f});
        }
        dot.Show(wall.has_value());
        if (!wall) return;
        const float size = std::max(Vector3::Distance(player->Head()->GetPosition(), wall->point) * kDotSize, 0.01f);
        dot.Put(wall->point, {0.0f, 0.0f, 0.0f, 1.0f});
        dot.Size({size, size, size});
    }

    void Fight::Fill(Board::View& view) const {
        view.health = me.health;
        view.shield = me.shield;
        view.kills = me.kills;
        view.active = active;
        view.hint = hint;
        for (std::size_t i = 0; i < view.guns.size(); ++i) {
            if (!Known(me.guns[i])) continue;
            const Weapon& weapon = Use(me.guns[i]);
            const Color colour = RankColour(match, me.guns[i].rank);
            const double rest = loads[i].ready - Runtime::Now();
            view.guns[i] = {Title(me.guns[i]), {colour.r, colour.g, colour.b, 1.0f}, loads[i].ammo, weapon.mag, loads[i].ready > 0.0 ? 1.0f - static_cast<float>(std::clamp(rest / weapon.reload, 0.0, 1.0)) : -1.0f};
        }
    }

    void Fight::Fill(Stance& stance) const {
        stance.flags |= (active ? kSecondSlot : 0) | (left ? kGunLeft : 0) | (emoting ? kEmoting : 0) | (loads[static_cast<std::size_t>(active)].ready > 0.0 ? kReloading : 0);
        stance.shots = count;
        if (const std::optional<Pose> barrel = Barrel()) stance.gun = Angles(barrel->rotation);
    }
}
