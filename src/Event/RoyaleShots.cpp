#include "RoyaleShots.hpp"
#include "Core.hpp"
#include "RoyaleWire.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace BloodedVR::Royale {
    using namespace Game;

    namespace {
        constexpr std::size_t kMostStreaks = 48;
        constexpr std::size_t kMostFlights = 16;
        constexpr std::size_t kMostClouds = 40;
        constexpr std::size_t kMostRows = 12;
        const Quaternion kStraight(0.0f, 0.0f, 0.0f, 1.0f);
        const Color kDust(0.95f, 0.90f, 0.80f, 0.7f);
        const Color kSmoke(0.80f, 0.80f, 0.86f, 0.45f);
        const Color kFire(1.0f, 0.58f, 0.25f, 0.9f);

        template <typename T>
        T& Free(std::deque<T>& list, std::size_t most, float T::*age) {
            const auto idle = std::find_if(list.begin(), list.end(), [](const T& one) { return !one.on; });
            if (idle != list.end()) return *idle;
            if (list.size() < most) return list.emplace_back();
            return *std::max_element(list.begin(), list.end(), [age](const T& left, const T& right) { return left.*age < right.*age; });
        }

        Color Fade(Color colour, float part) { return {colour.r * part, colour.g * part, colour.b * part, colour.a * part}; }
    }

    void Shots::Sound(const Held& gun, Vector3 place, float volume) {
        if (!armory.Shot(gun.weapon, place, volume)) kit.Play("shotbig", place, volume);
    }

    void Shots::Trace(Vector3 from, Vector3 way, float far, const Color& colour, bool burst) {
        Streak& streak = Free(streaks, kMostStreaks, &Streak::age);
        if (!streak.piece.Alive()) kit.Copy(streak.piece, "tracer");
        streak.from = from;
        streak.way = way;
        streak.turn = Scene::Look(way);
        streak.far = far;
        streak.age = 0.0f;
        streak.burst = burst;
        streak.on = true;
        streak.piece.Dye(colour);
    }

    void Shots::Puff(Vector3 place, float size, const Color& colour, float life) {
        Cloud& cloud = Free(clouds, kMostClouds, &Cloud::age);
        if (!cloud.piece.Alive()) kit.Copy(cloud.piece, "puff");
        cloud.place = place;
        cloud.size = size;
        cloud.colour = colour;
        cloud.life = life;
        cloud.age = 0.0f;
        cloud.on = true;
    }

    void Shots::Add(int slot, const Strike& strike) {
        if (!hits.empty() && (slot != hitSlot || (hits.size() >= kMostRows && !hits.contains(strike.number)))) {
            nextSend = 0.0;
            Send();
        }
        hitSlot = slot;
        Hit& hit = hits[strike.number];
        hit.number = strike.number;
        ++hit.bullets;
        if (strike.head) ++hit.heads;
    }

    void Shots::Send() {
        constexpr double kGap = 0.1;
        const double now = Runtime::Now();
        if (hits.empty() || now < nextSend) return;
        nextSend = now + kGap;
        std::vector<Hit> rows;
        for (const auto& [number, hit] : hits) rows.push_back(hit);
        hits.clear();
        RoyaleWire::Shoot(hitSlot, rows);
    }

    void Shots::Launch(const Held& gun, int slot, const Pose& muzzle, bool mine, bool stuck) {
        const Weapon& weapon = match.weapons[static_cast<std::size_t>(gun.weapon)];
        const auto idle = std::find_if(flights.begin(), flights.end(), [](const Flight& one) { return !one.on; });
        if (idle == flights.end() && flights.size() >= kMostFlights) return;
        Flight& flight = idle == flights.end() ? flights.emplace_back() : *idle;
        flight.weapon = gun.weapon;
        flight.slot = slot;
        flight.mine = mine;
        flight.place = muzzle.position;
        flight.speed = Scene::Turn(muzzle.rotation, {0.0f, 0.0f, weapon.speed});
        flight.left = stuck ? 0.0f : weapon.reach;
        flight.smoke = 0.0f;
        flight.on = true;
        flight.piece.Clear();
        armory.Make(flight.piece, weapon.splash > 0.0f ? kRocket : kArrow, 0);
        flight.piece.Put(flight.place, muzzle.rotation);
    }

    void Shots::Fire(int slot, const Held& gun, const Pose& muzzle, Vector3 eye, const std::vector<Target>& targets) {
        constexpr float kFlash = 0.05f;
        const Weapon& weapon = match.weapons[static_cast<std::size_t>(gun.weapon)];
        const bool stuck = !Clear(eye, muzzle.position);
        Sound(gun, muzzle.position, 1.0f);
        Puff(muzzle.position, kFlash, Fade(kFire, 0.7f), 0.08f);
        if (weapon.speed > 0.0f) return Launch(gun, slot, muzzle, true, stuck);
        if (stuck) return;
        const Color colour = RankColour(match, gun.rank);
        for (int i = 0; i < weapon.bullets; ++i) {
            const Vector3 way = Scatter(muzzle.rotation, weapon.spread, Luck(), Luck());
            const std::optional<RaycastHit> wall = Wall(muzzle.position, way, weapon.reach);
            const float reach = wall ? Vector3::Distance(muzzle.position, wall->point) : weapon.reach;
            const std::optional<Strike> strike = FirstHit(muzzle.position, way, targets, reach);
            if (strike) Add(slot, *strike);
            Trace(muzzle.position, way, strike ? strike->far : reach, colour, strike || wall);
        }
    }

    void Shots::Show(const People::Fired& shot, Vector3 eye) {
        constexpr float kHeard = 140.0f;
        constexpr float kSeen = 220.0f;
        constexpr float kFlash = 0.05f;
        const float away = Vector3::Distance(shot.muzzle.position, eye);
        if (away < kHeard) Sound(shot.gun, shot.muzzle.position, 0.9f);
        if (away > kSeen) return;
        const Weapon& weapon = match.weapons[static_cast<std::size_t>(shot.gun.weapon)];
        Puff(shot.muzzle.position, kFlash, Fade(kFire, 0.7f), 0.08f);
        if (weapon.speed > 0.0f) return Launch(shot.gun, 0, shot.muzzle, false, false);
        const Color colour = RankColour(match, shot.gun.rank);
        for (int i = 0; i < weapon.bullets; ++i) {
            const Vector3 way = Scatter(shot.muzzle.rotation, weapon.spread, Luck(), Luck());
            const std::optional<RaycastHit> wall = Wall(shot.muzzle.position, way, weapon.reach);
            Trace(shot.muzzle.position, way, wall ? Vector3::Distance(shot.muzzle.position, wall->point) : weapon.reach, colour, wall.has_value());
        }
    }

    void Shots::Explode(const Flight& flight, const std::vector<Target>& targets) {
        constexpr float kMiddle = 0.25f;
        constexpr float kBody = 0.2f;
        const float reach = match.weapons[static_cast<std::size_t>(flight.weapon)].splash;
        Puff(flight.place, reach * 0.45f, kFire, 0.45f);
        Puff(flight.place, reach * 0.26f, {1.0f, 0.90f, 0.55f, 0.9f}, 0.30f);
        for (int i = 0; i < 5; ++i) Puff(flight.place + Vector3(Luck() - 0.5f, Luck() * 0.8f, Luck() - 0.5f) * (reach * 0.5f), reach * 0.22f, kSmoke, 0.7f + Luck() * 0.3f);
        kit.Play("shotboom", flight.place);
        if (!flight.mine) return;
        std::vector<Hit> rows;
        for (const Target& target : targets) {
            const Vector3 middle = target.head - Vector3(0.0f, kMiddle, 0.0f);
            const int share = SplashShare(Vector3::Distance(middle, flight.place) - kBody, reach);
            if (share > 0 && rows.size() < kMostRows && (Clear(flight.place, middle) || Clear(flight.place, target.head))) rows.push_back({target.number, 1, 0, share});
        }
        if (!rows.empty()) RoyaleWire::Shoot(flight.slot, rows);
    }

    void Shots::Move(Flight& flight, float seconds, const std::vector<Target>& targets) {
        constexpr float kDrop = 4.0f;
        constexpr float kTrail = 0.045f;
        constexpr float kBack = 0.06f;
        const bool rocket = match.weapons[static_cast<std::size_t>(flight.weapon)].splash > 0.0f;
        if (!rocket) flight.speed.y -= kDrop * seconds;
        const float pace = flight.speed.magnitude();
        const Vector3 way = flight.speed * (1.0f / std::max(pace, 0.01f));
        const float step = std::min(pace * seconds, flight.left);
        const std::optional<RaycastHit> wall = Wall(flight.place, way, step);
        const float reach = wall ? Vector3::Distance(flight.place, wall->point) : step;
        const std::optional<Strike> strike = FirstHit(flight.place, way, targets, reach);
        flight.place = flight.place + way * (strike ? strike->far : std::max(reach - (wall ? kBack : 0.0f), 0.0f));
        flight.left -= step;
        flight.piece.Put(flight.place, Scene::Look(way));
        if (rocket && (flight.smoke += seconds) > kTrail) {
            flight.smoke = 0.0f;
            Puff(flight.place - way * 0.3f, 0.16f, kSmoke, 0.5f);
        }
        if (!strike && !wall && flight.left > 0.0f) return;
        flight.on = false;
        flight.piece.Show(false);
        if (rocket) return Explode(flight, targets);
        if (strike || wall) Puff(flight.place, 0.12f, kDust, 0.25f);
        if (strike && flight.mine) Add(flight.slot, *strike);
    }

    void Shots::Frame(float seconds, Vector3 eye, const std::vector<Target>& targets) {
        constexpr float kPace = 240.0f;
        constexpr float kLong = 11.0f;
        constexpr float kThick = 0.07f;
        constexpr float kBurst = 0.07f;
        for (Streak& streak : streaks) {
            if (!streak.on) continue;
            streak.age += seconds;
            const float front = std::min(streak.age * kPace, streak.far);
            const float back = std::max(streak.age * kPace - kLong, 0.0f);
            if (streak.burst && front >= streak.far) {
                streak.burst = false;
                Puff(streak.from + streak.way * streak.far, kBurst, kDust, 0.2f);
            }
            streak.on = back < streak.far;
            streak.piece.Show(streak.on);
            if (!streak.on) continue;
            const float wide = 1.0f + Vector3::Distance(eye, streak.from + streak.way * ((front + back) * 0.5f)) * kThick;
            streak.piece.Put(streak.from + streak.way * back, streak.turn);
            streak.piece.Size({wide, wide, std::max(front - back, 0.01f)});
        }
        for (Flight& flight : flights) {
            if (flight.on) Move(flight, seconds, targets);
        }
        for (Cloud& cloud : clouds) {
            if (!cloud.on) continue;
            cloud.age += seconds;
            const float part = cloud.age / cloud.life;
            cloud.on = part < 1.0f;
            cloud.piece.Show(cloud.on);
            if (!cloud.on) continue;
            const float size = cloud.size * (0.45f + 0.55f * std::sqrt(part));
            cloud.piece.Put(cloud.place, kStraight);
            cloud.piece.Size({size, size, size});
            cloud.piece.Dye(Fade(cloud.colour, 1.0f - part));
        }
    }
}
