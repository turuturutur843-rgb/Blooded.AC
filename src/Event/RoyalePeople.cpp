#include "RoyalePeople.hpp"
#include "Core.hpp"
#include "MenuUsers.hpp"
#include "Mods.hpp"
#include "Motion.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace BloodedVR::Royale {
    using namespace Game;

    namespace {
        constexpr double kBehind = 0.3;
        constexpr float kSeatBelow = 1.24f;

        bool Fighting(State state) { return state == State::Playing; }
    }

    Color Tint(float hue, float strength, float alpha) {
        const Color full = Hue(hue, alpha);
        return {Mix(1.0f, full.r, strength), Mix(1.0f, full.g, strength), Mix(1.0f, full.b, strength), alpha};
    }

    Color RankColour(const Match& match, int rank) {
        if (rank < 0 || rank >= static_cast<int>(match.ranks.size()) || match.ranks[static_cast<std::size_t>(rank)].strength < 0) return {0.82f, 0.86f, 0.92f, 1.0f};
        return Tint(static_cast<float>(match.ranks[static_cast<std::size_t>(rank)].hue) / 255.0f, 0.78f);
    }

    void People::Take(const Crowd& crowd, int me) {
        std::set<int> listed;
        for (const Person& person : crowd.people) {
            if (person.number == me) continue;
            listed.insert(person.number);
            people[person.number].person = person;
        }
        std::erase_if(people, [&listed](const auto& entry) { return !listed.contains(entry.first); });
        nextLook = 0.0;
    }

    void People::Take(const Moment& moment) {
        constexpr std::size_t kMost = 12;
        constexpr double kLost = 2.0;
        constexpr double kDrift = 0.02;
        const double gap = moment.heard - moment.at;
        if (!timed || gap < delay || gap > delay + kLost) delay = gap;
        else delay += (gap - delay) * kDrift;
        timed = true;
        for (const Seen& seen : moment.seen) {
            const auto found = people.find(seen.number);
            if (found == people.end()) continue;
            std::deque<Sample>& samples = found->second.samples;
            samples.push_back({moment.at, Stance::Unpack(seen.pose), seen.state, seen.gun});
            while (samples.size() > kMost) samples.pop_front();
        }
        for (const Body& body : moment.bodies) {
            if (const auto found = people.find(body.number); found != people.end()) found->second.body = body;
        }
    }

    void People::Gone(int number) {
        const auto found = people.find(number);
        if (found == people.end()) return;
        found->second.person.state = State::Out;
        found->second.samples.clear();
        Hide(found->second);
    }

    void People::FindAvatars() {
        constexpr double kGap = 0.5;
        const double now = Runtime::Now();
        if (now < nextLook) return;
        nextLook = now + kGap;
        std::map<std::uint32_t, NetPlayer*> here;
        for (NetPlayer* other : Mods::OtherPlayers()) here[MenuUsers::NumberOf(other)] = other;
        for (auto& [number, someone] : people) {
            const auto found = someone.person.net ? here.find(someone.person.net) : here.end();
            someone.avatar.Set(found == here.end() ? nullptr : found->second);
        }
    }

    bool People::Settle(Someone& someone, double time) const {
        constexpr int kMostShots = 24;
        std::deque<Sample>& samples = someone.samples;
        while (samples.size() > 1 && samples[1].at <= time) samples.pop_front();
        if (samples.empty()) return false;
        const Sample& from = samples.front();
        const Sample& to = samples.size() > 1 ? samples[1] : from;
        const double length = to.at - from.at;
        someone.state = from.state;
        someone.gun = from.gun;
        someone.stance = Stance::Between(from.stance, to.stance, length > 0.0 ? static_cast<float>(std::clamp((time - from.at) / length, 0.0, 1.0)) : 1.0f);
        const int fresh = someone.counted < 0 ? 0 : (from.stance.shots - someone.counted + kShotRounds) % kShotRounds;
        someone.counted = from.stance.shots;
        if (fresh <= kMostShots) someone.waiting = std::min(someone.waiting + fresh, kMostShots);
        return someone.state != State::Out;
    }

    bool People::Locate(Someone& someone, const View& view) const {
        constexpr float kSmooth = 14.0f;
        constexpr float kSnap = 3.0f;
        constexpr float kNear = 52.0f;
        constexpr float kStillNear = 58.0f;
        constexpr float kSame = 15.0f;
        const Stance& stance = someone.stance;
        const bool rides = stance.Has(kRiding);
        if (rides && !view.bus) return false;
        const bool fresh = !someone.seen || rides != someone.rides || Vector3::Distance(someone.local, stance.head) > kSnap;
        someone.local = fresh ? stance.head : Mix(someone.local, stance.head, Follow(kSmooth));
        someone.rides = rides;
        someone.place = rides ? view.bus->position + Scene::Turn(view.bus->rotation, someone.local) : view.island + someone.local;
        someone.yaw = stance.yaw;
        someone.pitch = stance.pitch;
        NetPlayer* avatar = someone.avatar.Get();
        ::Transform* head = avatar ? avatar->Part("head") : nullptr;
        const Vector3 there = head && head->Alive() ? head->GetPosition() : Vector3(0, 0, 0);
        someone.real = head && head->Alive() && Vector3::Distance(there, view.eye) < (someone.real ? kStillNear : kNear) && Vector3::Distance(there, someone.place) < kSame;
        if (someone.real) {
            const Vector3 look = Angles(head->GetRotation());
            someone.place = there;
            someone.pitch = look.x;
            someone.yaw = look.y;
        }
        someone.seen = true;
        return true;
    }

    Vector3 People::Palm(const Someone& someone, bool left) const {
        return someone.place + Scene::Turn(Scene::Euler(0.0f, someone.yaw, 0.0f), left ? someone.stance.left : someone.stance.right);
    }

    void People::DrawBody(Someone& someone, float away) {
        constexpr float kDetail = 25.0f;
        constexpr float kGolden = 0.618034f;
        const bool figure = !someone.real;
        const bool close = figure && away < kDetail;
        if (figure && !someone.dressed) {
            const Color colour = Tint(std::fmod(static_cast<float>(someone.person.number) * kGolden, 1.0f), 0.62f);
            kit.Copy(someone.head, "figure/head");
            kit.Copy(someone.chest, "figure/body");
            kit.Copy(someone.far, "figure/far");
            kit.Copy(someone.arms[0], "figure/armL");
            kit.Copy(someone.arms[1], "figure/armR");
            kit.Copy(someone.hands[0], "figure/handL");
            kit.Copy(someone.hands[1], "figure/handR");
            for (Piece* piece : {&someone.head, &someone.chest, &someone.far, &someone.arms[0], &someone.arms[1]}) piece->Dye(colour);
            someone.dressed = true;
        }
        for (Piece* piece : {&someone.head, &someone.chest, &someone.arms[0], &someone.arms[1], &someone.hands[0], &someone.hands[1]}) piece->Show(close);
        someone.far.Show(figure && !close);
        if (!figure) return;
        const Quaternion turn = Scene::Euler(0.0f, someone.yaw, 0.0f);
        if (!close) {
            someone.far.Put(someone.place, turn);
            return;
        }
        someone.head.Put(someone.place, Scene::Euler(someone.pitch, someone.yaw, 0.0f));
        someone.chest.Put(someone.place + Scene::Turn(turn, {0.0f, -0.13f, -0.06f}), turn);
        for (std::size_t i = 0; i < someone.arms.size(); ++i) {
            constexpr float kShortest = 0.05f;
            const Vector3 start = someone.place + Scene::Turn(turn, {i == 0 ? -0.10f : 0.10f, -0.17f, -0.06f});
            const Vector3 palm = Palm(someone, i == 0);
            const Vector3 way = palm - start;
            const float length = std::max(way.magnitude(), kShortest);
            const Quaternion along = way.magnitude() > kShortest ? Scene::Look(way) : turn;
            someone.arms[i].Put(start, along);
            someone.arms[i].Size({1.0f, 1.0f, length});
            someone.hands[i].Put(palm, along);
        }
    }

    void People::DrawGun(Someone& someone, float away) {
        constexpr float kFar = 90.0f;
        const bool left = someone.stance.Has(kGunLeft);
        const bool on = someone.gun.Real() && Fighting(someone.state) && !someone.stance.Has(kEmoting) && away < kFar;
        if (!on) {
            someone.weapon.Show(false);
            return;
        }
        const Scene::Pose grip = armory.Grip(someone.gun, left);
        if (!someone.weapon.Alive() || someone.carried != someone.gun || someone.carriedLeft != left || someone.carriedReal != someone.real) {
            someone.weapon.Clear();
            ::Transform* hand = someone.real ? Armory::Hand(someone.avatar.Get(), left) : nullptr;
            if ((someone.real && !hand) || !armory.Make(someone.weapon, someone.gun.weapon, someone.gun.rank)) return;
            if (hand) someone.weapon.Hang(hand, grip);
            someone.carried = someone.gun;
            someone.carriedLeft = left;
            someone.carriedReal = someone.real;
        }
        someone.weapon.Show(true);
        if (someone.real) return;
        const Vector3 aim = someone.stance.gun;
        const Quaternion turn = Scene::Euler(aim.x, aim.y, aim.z);
        someone.weapon.Put(Palm(someone, left) + Scene::Turn(turn * Undo(grip.rotation), grip.position), turn);
    }

    void People::DrawMark(Someone& someone, float away, bool on) {
        constexpr float kLift = 0.5f;
        constexpr float kGrow = 0.012f;
        on = on && Fighting(someone.state);
        if (on && !someone.mark.Alive()) kit.Copy(someone.mark, "marker");
        someone.mark.Show(on);
        if (!on) return;
        const float size = std::clamp(away * kGrow, 0.12f, 3.0f);
        someone.mark.Put(someone.place + Vector3(0.0f, kLift + size, 0.0f), {0.0f, 0.0f, 0.0f, 1.0f});
        someone.mark.Size({size, size, size});
        someone.mark.Dye(Tint(0.33f * std::clamp(static_cast<float>(someone.body.health) / kFull, 0.0f, 1.0f), 0.85f));
    }

    void People::Hide(Someone& someone) const {
        for (Piece* piece : {&someone.head, &someone.chest, &someone.far, &someone.mark, &someone.weapon, &someone.arms[0], &someone.arms[1], &someone.hands[0], &someone.hands[1]}) piece->Show(false);
        someone.seen = false;
        someone.real = false;
        someone.waiting = 0;
        someone.state = State::Out;
    }

    void People::Shoot(Someone& someone) {
        constexpr double kQuicker = 0.85;
        constexpr double kFastest = 0.05;
        const double now = Runtime::Now();
        if (someone.waiting <= 0 || now < someone.nextShot) return;
        if (!Fighting(someone.state) || !someone.gun.Real() || someone.gun.weapon >= static_cast<int>(match.weapons.size())) {
            someone.waiting = 0;
            return;
        }
        --someone.waiting;
        someone.nextShot = now + std::max(match.weapons[static_cast<std::size_t>(someone.gun.weapon)].gap * kQuicker, kFastest);
        const Vector3 aim = someone.stance.gun;
        Pose muzzle{Palm(someone, someone.stance.Has(kGunLeft)), Scene::Euler(aim.x, aim.y, aim.z), 1.0f};
        if (someone.weapon.Alive() && someone.weapon.Shown()) {
            const Pose world = someone.weapon.World();
            muzzle = {world.position + Scene::Turn(world.rotation, armory.Muzzle(someone.gun) * world.scale), world.rotation, 1.0f};
        }
        fired.push_back({someone.person.number, someone.gun, muzzle});
    }

    void People::Frame(const View& view) {
        const double time = Runtime::Now() - delay - kBehind;
        FindAvatars();
        for (auto& [number, someone] : people) {
            if (!Settle(someone, time) || !Locate(someone, view)) {
                Hide(someone);
                continue;
            }
            const float away = Vector3::Distance(someone.place, view.eye);
            DrawBody(someone, away);
            DrawGun(someone, away);
            DrawMark(someone, away, view.marks);
            Shoot(someone);
        }
    }

    std::vector<People::Fired> People::Shots() { return std::exchange(fired, {}); }

    std::vector<Target> People::Targets() const {
        std::vector<Target> targets;
        for (const auto& [number, someone] : people) {
            if (someone.seen && Fighting(someone.state)) targets.push_back({number, someone.place});
        }
        return targets;
    }

    std::vector<People::Note> People::Notes() const {
        std::vector<Note> notes;
        for (const auto& [number, someone] : people) {
            if (someone.seen) notes.push_back({number, someone.person.name, someone.place, someone.state, someone.body});
        }
        return notes;
    }

    std::optional<Vector3> People::Head(int number) const {
        const auto found = people.find(number);
        if (found == people.end() || !found->second.seen) return std::nullopt;
        return found->second.place;
    }

    std::optional<Pose> People::Seated() const {
        for (const auto& [number, someone] : people) {
            if (someone.seen && someone.state == State::Throne) return Pose{someone.place - Vector3(0.0f, kSeatBelow, 0.0f), Scene::Euler(0.0f, someone.stance.gun.y, 0.0f), 1.0f};
        }
        return std::nullopt;
    }

    std::string People::Name(int number) const {
        const auto found = people.find(number);
        return found == people.end() ? "" : found->second.person.name;
    }
}
