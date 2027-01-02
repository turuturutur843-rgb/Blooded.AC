#include "RoyaleField.hpp"
#include "Core.hpp"
#include "JsonRead.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace BloodedVR::Royale {
    using BNM::Structures::Unity::Vector4;

    namespace {
        constexpr std::size_t kMostChests = 24;
        constexpr float kChestFar = 70.0f;
        constexpr float kLidOpen = 100.0f;
        const Quaternion kStraight(0.0f, 0.0f, 0.0f, 1.0f);

        std::vector<float> Row(const nlohmann::json& row) {
            std::vector<float> numbers;
            for (const nlohmann::json& number : row) numbers.push_back(number.is_number() ? number.get<float>() : 0.0f);
            return numbers;
        }
    }

    Field::Field(Kit& kit, Vector3 spot) : kit(kit), spot(spot) {
        Read();
        kit.Move(spot);
        const auto need = [&kit](Piece& piece, const std::string& path) {
            if (!kit.Take(piece, path)) throw std::runtime_error("The event file is damaged");
        };
        need(land, "land");
        need(sky, "sky");
        need(wall, "wall");
        need(bus, "bus");
        need(throne, "throne");
        need(stand, "stand");
        for (std::size_t i = 0; i < fans.size(); ++i) {
            need(fans[i], "bus/fan" + std::to_string(i));
            need(flames[i], "bus/flame" + std::to_string(i));
        }
        for (const std::string& name : kit.Names("land")) {
            if (name.starts_with("solid")) ++solids;
            if (!name.starts_with("fine")) continue;
            Detail& detail = details.emplace_back();
            need(detail.piece, "land/" + name);
            detail.middle = kit.Middle("land/" + name);
        }
    }

    Field::~Field() { Shaders::Set(Shaders::Id("_BloodedVRShow"), {0.0f, 0.0f, 0.0f, 0.0f}); }

    void Field::Read() {
        const nlohmann::json words = nlohmann::json::parse(kit.Words(), nullptr, false);
        if (!words.is_object() || !words.contains("chests") || !words.contains("places") || !words.contains("slots")) throw std::runtime_error("The event file is damaged");
        radius = Json::Real(words, "radius");
        for (const nlohmann::json& row : words["chests"]) {
            if (const std::vector<float> n = Row(row); n.size() >= 4) chests.push_back({{n[0], n[1], n[2]}, n[3], 0.0f});
        }
        for (const nlohmann::json& row : words["places"]) {
            if (const std::vector<float> n = Row(row); n.size() >= 4 && row[0].is_string()) spots.push_back({row[0].get<std::string>(), n[1], n[2], n[3]});
        }
        for (const nlohmann::json& row : words["slots"]) {
            if (const std::vector<float> n = Row(row); n.size() >= 3) slots.push_back({n[0], n[1], n[2]});
        }
        if (slots.empty()) throw std::runtime_error("The event file is damaged");
    }

    bool Field::Warm() {
        if (warmed >= solids) return true;
        kit.Lift("land/solid" + std::to_string(warmed++));
        return false;
    }

    void Field::Open(int chest, bool now) {
        if (chest < 0 || chest >= static_cast<int>(chests.size())) return;
        opened.insert(chest);
        if (now) chests[static_cast<std::size_t>(chest)].lid = 1.0f;
    }

    int Field::ChestNear(Vector3 place, float reach) const {
        int found = -1;
        for (std::size_t i = 0; i < chests.size(); ++i) {
            const float far = Vector3::Distance(place, ChestSpot(static_cast<int>(i)));
            if (far >= reach || opened.contains(static_cast<int>(i))) continue;
            reach = far;
            found = static_cast<int>(i);
        }
        return found;
    }

    Vector3 Field::ChestSpot(int chest) const { return chests[static_cast<std::size_t>(chest)].place + Vector3(0.0f, 0.35f, 0.0f); }

    Vector3 Field::Slot(int number) const { return slots[static_cast<std::size_t>(std::max(number, 0)) % slots.size()]; }

    std::string Field::Name(Vector3 place) const {
        for (const Spot& here : spots) {
            if (std::hypot(place.x - here.x, place.z - here.z) < here.radius) return here.name;
        }
        return "";
    }

    void Field::Near(Vector3 eye) {
        constexpr double kGap = 0.25;
        constexpr float kFine = 80.0f;
        constexpr float kSlack = 8.0f;
        const double now = Runtime::Now();
        if (now < nextLook) return;
        nextLook = now + kGap;
        for (Detail& detail : details) detail.piece.Show(Vector3::Distance(eye, detail.middle) < kFine + (detail.piece.Shown() ? kSlack : 0.0f));
        std::vector<std::pair<float, int>> close;
        for (std::size_t i = 0; i < chests.size(); ++i) {
            const float far = Vector3::Distance(eye, chests[i].place);
            if (far < kChestFar) close.emplace_back(far, static_cast<int>(i));
        }
        std::sort(close.begin(), close.end());
        if (close.size() > kMostChests) close.resize(kMostChests);
        const auto wanted = [&close](int chest) { return std::any_of(close.begin(), close.end(), [chest](const auto& one) { return one.second == chest; }); };
        for (Shown& one : shown) {
            if (one.chest >= 0 && !wanted(one.chest)) one.chest = -1;
        }
        for (const auto& [far, chest] : close) {
            if (std::any_of(shown.begin(), shown.end(), [chest = chest](const Shown& one) { return one.chest == chest; })) continue;
            auto free = std::find_if(shown.begin(), shown.end(), [](const Shown& one) { return one.chest < 0; });
            if (free == shown.end()) {
                Shown& made = shown.emplace_back();
                kit.Copy(made.box, "chest/box");
                kit.Copy(made.lid, "chest/lid");
                kit.Copy(made.beam, "chest/beam");
                free = std::prev(shown.end());
            }
            free->chest = chest;
        }
    }

    void Field::DrawChests(const View& view) {
        constexpr float kOpenSpeed = 2.6f;
        const Vector3 hinge(0.0f, 0.505f, -0.31f);
        for (Shown& one : shown) {
            const bool on = one.chest >= 0;
            one.box.Show(on);
            one.lid.Show(on);
            one.beam.Show(on && !opened.contains(one.chest));
            if (!on) continue;
            Chest& chest = chests[static_cast<std::size_t>(one.chest)];
            if (opened.contains(one.chest)) chest.lid = std::min(chest.lid + view.seconds * kOpenSpeed, 1.0f);
            const float ease = 1.0f - (1.0f - chest.lid) * (1.0f - chest.lid);
            const Vector3 place = view.island + chest.place;
            const Quaternion turn = Scene::Euler(0.0f, chest.yaw, 0.0f);
            one.box.Put(place, turn);
            one.lid.Put(place + Scene::Turn(turn, hinge), turn * Scene::Euler(-kLidOpen * ease, 0.0f, 0.0f));
            one.beam.Put(place + Vector3(0.0f, 0.3f, 0.0f), turn);
        }
    }

    void Field::Frame(const View& view) {
        constexpr float kWallLow = -12.0f;
        constexpr float kWallHigh = 75.0f;
        constexpr float kThinnest = 0.05f;
        constexpr float kFanSpeed = 900.0f;
        constexpr float kClock = 1000.0f;
        static const int show = Shaders::Id("_BloodedVRShow");
        static const int middle = Shaders::Id("_BloodedVRSpot");
        static const int ring = Shaders::Id("_BloodedVRRing");
        static const int next = Shaders::Id("_BloodedVRNext");
        static const int me = Shaders::Id("_BloodedVRMe");
        const auto circle = [](const std::optional<Circle>& from) { return from ? Vector4(from->x, from->z, from->radius, 1.0f) : Vector4(0.0f, 0.0f, 0.0f, 0.0f); };
        if (!kit.Alive()) throw std::runtime_error("The game removed the map");
        Shaders::Set(show, {std::fmod(view.time + kClock, kClock), 1.0f, Scene::Linear() ? 1.0f : 0.0f, 0.0f});
        Shaders::Set(middle, {view.island.x, view.island.y, view.island.z, 0.0f});
        Shaders::Set(ring, circle(view.ring));
        Shaders::Set(next, circle(view.next));
        Shaders::Set(me, {view.me.x, view.me.z, std::sin(view.yaw / kDegrees), std::cos(view.yaw / kDegrees)});
        if (!placed || !(drawn == view.island)) {
            placed = true;
            drawn = view.island;
            land.Put(view.island, kStraight);
        }
        land.Show(true);
        sky.Show(true);
        wall.Show(view.ring.has_value() && view.ring->radius > kThinnest);
        if (view.ring && wall.Shown()) {
            wall.Put(view.island + Vector3(view.ring->x, kWallLow, view.ring->z), kStraight);
            wall.Size({view.ring->radius, kWallHigh, view.ring->radius});
        }
        bus.Show(view.bus.has_value());
        if (view.bus) {
            bus.Solid(view.rides);
            bus.Put(view.bus->position, view.bus->rotation);
            for (std::size_t i = 0; i < fans.size(); ++i) {
                const float side = i == 0 ? -1.0f : 1.0f;
                const float burn = 1.0f + 0.16f * std::sin(view.time * 31.0f + side) + 0.1f * std::sin(view.time * 47.0f);
                fans[i].PutLocal({side * 4.9f, 0.90f, 0.65f}, Scene::Euler(0.0f, std::fmod(view.time * kFanSpeed * side, 360.0f), 0.0f));
                flames[i].Size({1.0f, 1.0f, burn});
            }
        }
        throne.Show(view.throne.has_value());
        if (view.throne) throne.Put(view.throne->position, view.throne->rotation);
        stand.Show(view.stand.has_value());
        if (view.stand) stand.Put(view.island + *view.stand, kStraight);
        Near(view.eye - view.island);
        DrawChests(view);
    }
}
