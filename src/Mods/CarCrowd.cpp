#include "CarCrowd.hpp"
#include "CarDash.hpp"
#include "CarItems.hpp"
#include "CarParts.hpp"
#include "CarPlace.hpp"
#include "CarWheel.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "NetObject.hpp"
#include "Online.hpp"
#include "Pace.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace BloodedVR::CarCrowd {
    using namespace Game;

    namespace {
        constexpr double kLiveGap = 0.4;
        constexpr double kLost = 3.0;
        constexpr double kFindGap = 0.5;
        constexpr float kFar = 90.0f;
        constexpr float kCabin = 14.0f;
        constexpr std::size_t kMostCars = 3;
        constexpr float kWheelTurn = 5.0f;
        constexpr float kLoose = 0.1f;
        constexpr float kLooseSize = 0.35f;
        constexpr float kLooseSpeed = 0.03f;
        constexpr float kDegrees = 57.29578f;

        struct Piece {
            Ref<::Component> object;
            Ref<::Transform> place;
            NetObject::Veil veil;
            std::uint32_t id = 0;
        };

        struct Guest {
            Online::SeenCar seen;
            CarNote::Look look;
            CarNote::Live from;
            CarNote::Live to;
            CarNote::Live now;
            CarParts::Plan plan;
            CarModel model;
            CarDash dash;
            std::list<Piece> pieces;
            std::optional<CarPlace::Spot> spot;
            Scene::Pose seat;
            double changed = -10.0;
            double nextFind = 0.0;
            float distance = 1000.0f;
            bool usable = false;
            bool alive = false;
            bool sounding = false;
            bool cabin = false;
        };

        std::map<std::uint32_t, std::unique_ptr<Guest>> guests;
        Pace live;

        Scene::Quaternion Back(const Scene::Quaternion& turn) { return {-turn.x, -turn.y, -turn.z, turn.w}; }

        void Uncover(Guest& guest) {
            for (Piece& piece : guest.pieces) piece.veil.Lift();
        }

        void Leave(std::uint32_t id, Guest& guest) {
            Uncover(guest);
            EngineVoice::Leave(id);
        }

        void Take(Guest& guest, Online::SeenCar&& seen, double now) {
            if (static_cast<const Online::Car&>(guest.seen) != seen) {
                const std::optional<CarNote::Look> look = CarNote::ReadLook(seen.look);
                guest.usable = look.has_value() && !seen.items.empty();
                if (look) {
                    guest.look = *look;
                    guest.plan = CarParts::Make(look->kind, look->accent, look->fit);
                }
                if (guest.seen.items != seen.items) {
                    Uncover(guest);
                    guest.pieces.clear();
                    for (const std::uint32_t id : seen.items) guest.pieces.emplace_back().id = !guest.pieces.empty() && id == seen.items.front() ? 0 : id;
                    guest.nextFind = 0.0;
                }
            }
            if (guest.usable && seen.heard != guest.seen.heard) {
                if (const std::optional<CarNote::Live> next = CarNote::ReadLive(seen.live, guest.look)) {
                    guest.from = guest.alive ? guest.now : *next;
                    guest.to = *next;
                    guest.changed = now;
                    guest.alive = true;
                }
            }
            guest.seen = std::move(seen);
        }

        void Seek(Guest& guest, double now) {
            if (now < guest.nextFind) return;
            guest.nextFind = now + kFindGap;
            for (Piece& piece : guest.pieces) {
                if (piece.id == 0 || piece.place.Get()) continue;
                ::Component* found = NetObject::Find(piece.id);
                ::Component* body = found ? found->GetComponentInChildren(::Rigidbody::GetType(), true) : nullptr;
                piece.object.Set(found);
                piece.place.Set(body && body->Alive() ? body->GetTransform() : nullptr);
            }
        }

        bool Locate(Guest& guest) {
            static std::vector<CarPlace::Mark> marks;
            marks.clear();
            const float size = guest.look.size;
            ::Transform* first = nullptr;
            const CarParts::Piece* plan = guest.plan.pieces.data();
            const CarParts::Piece* end = plan + guest.plan.pieces.size();
            const CarParts::Piece* known = nullptr;
            for (const Piece& piece : guest.pieces) {
                if (plan == end) break;
                const CarParts::Piece& wanted = *plan++;
                ::Transform* place = wanted.rotor ? nullptr : piece.place.Get();
                if (!place) continue;
                const Vector3 seen = place->GetPosition();
                if (!std::isfinite(seen.x + seen.y + seen.z)) continue;
                marks.push_back({Vector3(wanted.at[0], wanted.at[1], wanted.at[2]) * size, seen, &wanted == guest.plan.pieces.data()});
                if (first) continue;
                first = place;
                known = &wanted;
            }
            if (!first) return false;
            const float loose = kLoose + kLooseSize * size + kLooseSpeed * std::fabs(guest.now.moves.speed);
            std::optional<CarPlace::Spot> spot = CarPlace::Find(marks, loose, CarItems::kAside, guest.spot);
            if (!spot) {
                const float yaw = guest.spot ? guest.spot->yaw : CarPlace::Heading(first->GetRotation() * Back({known->turn[0], known->turn[1], known->turn[2], known->turn[3]}));
                spot = CarPlace::Spot{marks.front().seen - Scene::Turn(Scene::Euler(0.0f, yaw * kDegrees, 0.0f), marks.front().at), yaw};
            }
            guest.spot = spot;
            guest.seat = {spot->position, Scene::Euler(0.0f, spot->yaw * kDegrees, 0.0f), size};
            guest.distance = Vector3::Distance(guest.seat.position, player->Head()->GetPosition());
            return true;
        }

        void Draw(Guest& guest, double now, float seconds) {
            guest.cabin = guest.distance < kCabin * (guest.cabin ? 1.2f : 1.0f);
            const CarModel::Design design{guest.look.kind, guest.look.accent, guest.look.fit, guest.cabin};
            const CarModel::Place place{guest.seat, {0, 0, 0}, true};
            guest.model.Show(design, place, guest.now.moves, now, seconds);
            if (!guest.model.Ready()) return;
            for (Piece& piece : guest.pieces) piece.veil.Keep(piece.object.Get(), now);
            if (!guest.cabin) {
                guest.dash.Hide();
                return;
            }
            const bool yoke = guest.now.moves.dial.air;
            const CarDash::Look look{guest.look.accent, guest.look.redline, true, yoke};
            const CarDash::Reading reading{guest.now.moves.steer * kWheelTurn, 0.0f, guest.now.sound.rpm, guest.now.moves.dial};
            guest.dash.Show(look, place, CarDash::Wheel(guest.seat, guest.look.fit.far, guest.look.fit.low, CarWheel::kRadius), reading, now);
        }

        void Hide(Guest& guest) {
            Uncover(guest);
            if (!guest.model.Ready()) return;
            guest.model.Hide();
            guest.dash.Hide();
        }

        void Play(std::uint32_t id, Guest& guest, double now) {
            const bool audible = guest.alive && !guest.look.mic && guest.distance < kFar && now - guest.changed < kLost && Options::carsVolume.Float() > 0.0f;
            if (!audible) {
                if (std::exchange(guest.sounding, false)) EngineVoice::Leave(id);
                return;
            }
            guest.sounding = true;
            const Scene::Vector3 engine = guest.seat.World().Point({0.3f, -0.5f, 1.0f});
            EngineVoice::Ear ear = Hear(engine);
            ear.left *= Options::carsVolume.Float();
            ear.right *= Options::carsVolume.Float();
            EngineVoice::Other(id, guest.now.sound, now, ear);
            if (!SoundBoard::Awake()) SoundBoard::Wake();
        }

        void Meet(double now) {
            std::map<std::uint32_t, Online::SeenCar> cars = Online::Cars();
            for (auto guest = guests.begin(); guest != guests.end();) {
                if (cars.contains(guest->first)) {
                    ++guest;
                    continue;
                }
                Leave(guest->first, *guest->second);
                guest = guests.erase(guest);
            }
            for (auto& [id, seen] : cars) {
                std::unique_ptr<Guest>& guest = guests[id];
                if (!guest) guest = std::make_unique<Guest>();
                Take(*guest, std::move(seen), now);
            }
        }
    }

    const void* Session() { return NetPlayer::Runner(); }

    EngineVoice::Ear Hear(Scene::Vector3 engine) {
        const Scene::Pose head{player->Head()->GetPosition(), player->Head()->GetRotation(), 1.0f};
        const Scene::Vector3 way = head.Local({engine, {0, 0, 0, 1}, 1.0f}).position;
        const float distance = std::sqrt(Vector3::Dot(way, way));
        return EngineVoice::From(way.x / std::max(distance, 0.01f), distance);
    }

    void Share(const CarNote::Look& look, const CarNote::Live& now, const std::vector<std::uint32_t>& items) {
        if (items.empty()) return Online::SetCar(std::nullopt);
        Online::SetCar(Online::Car{CarNote::Write(look), items});
        if (live.Due(kLiveGap)) Online::CarLive(CarNote::Write(now));
    }

    void Quit() { Online::SetCar(std::nullopt); }

    void Tick() {
        static double last = 0.0;
        const double now = Runtime::Now();
        const auto seconds = static_cast<float>(std::clamp(now - last, 0.001, 0.1));
        last = now;
        Meet(now);
        if (guests.empty()) return;
        std::vector<Guest*> near;
        for (auto& [id, guest] : guests) {
            guest->now = CarNote::Between(guest->from, guest->to, static_cast<float>((now - guest->changed) / kLiveGap));
            guest->distance = 1000.0f;
            if (!guest->usable) continue;
            Seek(*guest, now);
            if (Locate(*guest) && guest->distance < kFar) near.push_back(guest.get());
        }
        std::sort(near.begin(), near.end(), [](const Guest* first, const Guest* second) { return first->distance < second->distance; });
        if (near.size() > kMostCars) near.resize(kMostCars);
        for (auto& [id, guest] : guests) {
            if (std::find(near.begin(), near.end(), guest.get()) != near.end()) Draw(*guest, now, seconds);
            else Hide(*guest);
            Play(id, *guest, now);
        }
    }
}
