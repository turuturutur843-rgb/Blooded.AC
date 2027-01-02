#include "RoyaleWire.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include "RoyaleParse.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>

namespace BloodedVR::RoyaleWire {
    using namespace Royale;
    using namespace Json;

    namespace {
        constexpr std::size_t kMostNews = 400;
        constexpr std::size_t kMostPeople = 80;
        constexpr std::size_t kMostList = 400;
        constexpr double kSeconds = 0.001;
        constexpr float kMetres = 0.01f;

        std::mutex lock;
        std::deque<News> news;

        void Add(News next) {
            std::scoped_lock guard(lock);
            news.push_back(std::move(next));
            while (news.size() > kMostNews) news.pop_front();
        }

        int At(const json& list, std::size_t place, int other = 0) {
            return list.is_array() && place < list.size() && list[place].is_number() ? static_cast<int>(std::lround(list[place].get<double>())) : other;
        }

        float RealAt(const json& list, std::size_t place) { return list.is_array() && place < list.size() && list[place].is_number() ? list[place].get<float>() : 0.0f; }

        int Whole(const json& from, const char* key) { return static_cast<int>(Number(from, key)); }

        State StateOf(int number) { return static_cast<State>(std::clamp(number, 0, 3)); }

        std::vector<json> List(const json& from, const char* key, std::size_t most) {
            const json list = Part(from, key);
            if (!list.is_array() || list.size() > most) return {};
            return {list.begin(), list.end()};
        }

        Match ReadMatch(const json& message, double now) {
            Match match;
            match.id = Whole(message, "id");
            match.start = now - static_cast<double>(Number(message, "at")) * kSeconds;
            match.room = Text(message, "room");
            match.everywhere = Yes(message, "everywhere", false);
            match.mine = Yes(message, "mine", false);
            match.by = static_cast<std::uint32_t>(Number(message, "by"));
            const json spot = Part(message, "spot");
            match.spot = {RealAt(spot, 0), RealAt(spot, 1), RealAt(spot, 2)};
            const json bus = Part(message, "bus");
            for (std::size_t i = 0; i < match.bus.size(); ++i) match.bus[i] = RealAt(bus, i);
            match.high = Real(message, "high");
            match.ride = static_cast<double>(Number(message, "ride")) * kSeconds;
            for (const json& gun : List(message, "guns", kMostList)) {
                match.weapons.push_back({Text(gun, "item"), Text(gun, "name"), Real(gun, "hurt"), Real(gun, "gap") * kSeconds, std::max(Whole(gun, "bullets"), 1), Real(gun, "spread"), std::max(Whole(gun, "mag"), 1),
                                         Real(gun, "reload") * kSeconds, Real(gun, "reach"), Real(gun, "speed"), Real(gun, "splash"), Yes(gun, "auto", false)});
            }
            for (const json& rank : List(message, "ranks", kMostList)) match.ranks.push_back({Text(rank, "name"), Whole(rank, "hue"), Whole(rank, "strength"), Real(rank, "size")});
            match.heal = Text(message, "heal");
            match.shield = Text(message, "shield");
            return match;
        }

        Crowd ReadCrowd(const json& message) {
            Crowd crowd;
            for (const json& person : List(message, "people", kMostPeople)) {
                if (!person.is_array() || person.size() < 5 || !person[1].is_string()) continue;
                crowd.people.push_back({At(person, 0), person[1].get<std::string>(), At(person, 2), person[3].is_number_integer() ? static_cast<std::uint32_t>(person[3].get<std::int64_t>()) : 0u, StateOf(At(person, 4))});
            }
            return crowd;
        }

        Me ReadMe(const json& message) {
            Me me;
            me.number = Whole(message, "n");
            me.state = StateOf(Whole(message, "st"));
            me.health = Real(message, "hp");
            me.shield = Real(message, "sh");
            const json guns = Part(message, "g");
            for (std::size_t i = 0; i < me.guns.size(); ++i) {
                if (guns.is_array() && i < guns.size() && guns[i].is_array()) me.guns[i] = {At(guns[i], 0, -1), At(guns[i], 1)};
            }
            me.kills = Whole(message, "k");
            me.by = Whole(message, "by");
            me.hurt = Whole(message, "d");
            me.jelly = Whole(message, "jelly");
            me.place = Whole(message, "place");
            if (const json got = Part(message, "got"); got.is_array()) me.got = std::pair(At(got, 0), At(got, 1));
            return me;
        }

        Circle ReadCircle(const json& message, const char* key) {
            const json list = Part(message, key);
            return {RealAt(list, 0), RealAt(list, 1), RealAt(list, 2)};
        }

        Ring ReadRing(const json& message, double now) {
            return {Whole(message, "k"), Whole(message, "of"), now + static_cast<double>(Number(message, "at")) * kSeconds, static_cast<double>(Number(message, "wait")) * kSeconds,
                    std::max(static_cast<double>(Number(message, "shrink")) * kSeconds, 0.1), ReadCircle(message, "from"), ReadCircle(message, "to"), Whole(message, "hurt")};
        }

        Moment ReadMoment(const json& message, double now) {
            constexpr std::size_t kBefore = 2;
            Moment moment;
            moment.at = static_cast<double>(Number(message, "at")) * kSeconds;
            moment.heard = now;
            moment.left = Whole(message, "l");
            for (const json& row : List(message, "p", kMostPeople)) {
                if (!row.is_array() || row.size() < kBefore + kPoseNumbers + 2) continue;
                Seen seen{At(row, 0), StateOf(At(row, 1)), {}, {At(row, kBefore + kPoseNumbers, -1), At(row, kBefore + kPoseNumbers + 1)}};
                for (int i = 0; i < kPoseNumbers; ++i) seen.pose[static_cast<std::size_t>(i)] = At(row, kBefore + static_cast<std::size_t>(i));
                moment.seen.push_back(seen);
            }
            for (const json& row : List(message, "h", kMostPeople)) moment.bodies.push_back({At(row, 0), At(row, 1), At(row, 2), At(row, 3)});
            return moment;
        }

        Loot ReadLoot(const json& message) {
            Loot loot{Whole(message, "c"), Whole(message, "by"), {}};
            for (const json& row : List(message, "d", kMostList)) {
                loot.drops.push_back({At(row, 0), At(row, 1), At(row, 2), {static_cast<float>(At(row, 3)) * kMetres, static_cast<float>(At(row, 4)) * kMetres, static_cast<float>(At(row, 5)) * kMetres}});
            }
            return loot;
        }
    }

    void Take(const json& message) {
        const std::string kind = Text(message, "t");
        const double now = Runtime::Now();
        if (kind == "rb") Add(ReadMatch(message, now));
        else if (kind == "rb_list") Add(ReadCrowd(message));
        else if (kind == "rb_you") Add(ReadMe(message));
        else if (kind == "rb_ring") Add(ReadRing(message, now));
        else if (kind == "rb_s") Add(ReadMoment(message, now));
        else if (kind == "rb_did") Add(Did{Whole(message, "n"), Whole(message, "d"), Yes(message, "head", false), Yes(message, "out", false), Yes(message, "sh", false)});
        else if (kind == "rb_kill") Add(Fall{Whole(message, "n"), Whole(message, "by"), Whole(message, "w"), Whole(message, "left")});
        else if (kind == "rb_loot") Add(ReadLoot(message));
        else if (kind == "rb_opened") Add(Opened{Numbers<int>(message, "c", kMostList)});
        else if (kind == "rb_gone") Add(Gone{Whole(message, "d"), Whole(message, "by")});
        else if (kind == "rb_end") Add(Ending{Whole(message, "n"), Text(message, "name"), Whole(message, "kills"), Whole(message, "of")});
    }

    void Receive(const std::string& text) {
        const json message = json::parse(text, nullptr, false);
        if (!message.is_discarded() && message.is_object()) Take(message);
    }

    std::vector<News> Drain() {
        std::scoped_lock guard(lock);
        std::vector<News> all(std::make_move_iterator(news.begin()), std::make_move_iterator(news.end()));
        news.clear();
        return all;
    }

    void Start(bool everywhere, Told done) { Online::Question(json({{"t", "rb_start"}, {"everywhere", everywhere}}).dump(), std::move(done)); }

    void Stop(Told done) { Online::Question(json({{"t", "rb_stop"}}).dump(), std::move(done)); }

    void Ready(const std::string& name, bool throne, Told done) {
        Online::Question(json({{"t", "rb_ready"}, {"name", name}, {"throne", throne}}).dump(-1, ' ', false, json::error_handler_t::replace), std::move(done));
    }

    void Leave() { Online::Tell(R"({"t":"rb_leave"})"); }

    void Jump() { Online::Tell(R"({"t":"rb_jump"})"); }

    void Pose(const std::array<int, kPoseNumbers>& numbers) { Online::Tell(json({{"t", "rb_p"}, {"v", numbers}}).dump()); }

    void Shoot(int slot, const std::vector<Hit>& hits) {
        json list = json::array();
        for (const Hit& hit : hits) list.push_back({hit.number, hit.bullets, hit.heads, hit.share});
        Online::Tell(json({{"t", "rb_hit"}, {"g", slot}, {"v", list}}).dump());
    }

    void Open(int chest) { Online::Tell(json({{"t", "rb_open"}, {"c", chest}}).dump()); }

    void Pick(int drop, int slot) { Online::Tell(json({{"t", "rb_take"}, {"d", drop}, {"g", slot}}).dump()); }
}
