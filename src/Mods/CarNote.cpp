#include "CarNote.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace BloodedVR::CarNote {
    namespace {
        constexpr int kVersion = 1;
        constexpr std::size_t kLook = 21;
        constexpr std::size_t kLive = 23;
        constexpr int kHorn = 1;
        constexpr int kReverse = 2;
        constexpr int kFlying = 4;
        constexpr int kShifting = 8;
        constexpr int kMostCount = 1000000;

        int Hundredths(float value) { return static_cast<int>(std::lround(value * 100.0f)); }
        int Count(unsigned value) { return static_cast<int>(value % kMostCount); }

        struct Reader {
            const std::vector<int>& numbers;
            std::size_t at = 0;

            int Next(int least, int most) { return std::clamp(numbers[at++], least, most); }
            float Share(float least, float most) { return std::clamp(static_cast<float>(numbers[at++]) * 0.01f, least, most); }
            unsigned Count() { return static_cast<unsigned>(Next(0, kMostCount)); }
        };

        float Mix(float from, float to, float share) { return from + (to - from) * share; }
    }

    std::vector<int> Write(const Look& look) {
        const auto part = [&](std::size_t i) { return std::clamp(static_cast<int>(std::lround(look.accent[i] * 255.0f)), 0, 255); };
        const EngineSound::Tune& tune = look.tune;
        return {kVersion, look.kind, part(0) << 16 | part(1) << 8 | part(2), Hundredths(look.fit.floor), Hundredths(look.fit.far), Hundredths(look.fit.low), Hundredths(look.size), look.mic ? 1 : 0,
                static_cast<int>(look.idle), static_cast<int>(look.redline), Hundredths(tune.volume), Hundredths(tune.pitch), Hundredths(tune.exhaust), Hundredths(tune.intake), Hundredths(tune.rattle), Hundredths(tune.pops),
                Hundredths(tune.rough), Hundredths(tune.tyres), static_cast<int>(tune.muffler), static_cast<int>(tune.turbo), static_cast<int>(tune.horn)};
    }

    std::optional<Look> ReadLook(const std::vector<int>& numbers) {
        if (numbers.size() < kLook || numbers[0] != kVersion) return std::nullopt;
        Reader read{numbers, 1};
        Look look;
        look.kind = read.Next(0, static_cast<int>(EngineSound::Kinds().size()) - 1);
        const int colour = read.Next(0, 0xffffff);
        look.accent = {static_cast<float>(colour >> 16 & 255) / 255.0f, static_cast<float>(colour >> 8 & 255) / 255.0f, static_cast<float>(colour & 255) / 255.0f, 1.0f};
        look.fit.floor = read.Share(0.7f, 1.3f);
        look.fit.far = read.Share(0.2f, 0.7f);
        look.fit.low = read.Share(0.0f, 0.7f);
        look.fit.bodied = true;
        look.size = read.Share(0.1f, 10.0f);
        look.mic = read.Next(0, 1) == 1;
        look.idle = static_cast<float>(read.Next(200, 60000));
        look.redline = std::max(static_cast<float>(read.Next(500, 60000)), look.idle * 1.5f);
        EngineSound::Tune& tune = look.tune;
        for (float* part : {&tune.volume, &tune.pitch, &tune.exhaust, &tune.intake, &tune.rattle, &tune.pops, &tune.rough, &tune.tyres}) *part = read.Share(0.0f, 3.0f);
        tune.volume = std::min(tune.volume, 2.0f);
        tune.pitch = std::clamp(tune.pitch, 0.25f, 2.0f);
        tune.muffler = static_cast<EngineSound::Muffler>(read.Next(0, static_cast<int>(EngineSound::Muffler::Quiet)));
        tune.turbo = static_cast<EngineSound::Turbo>(read.Next(0, static_cast<int>(EngineSound::Turbo::Flutter)));
        tune.horn = static_cast<EngineSound::Horn>(read.Next(0, static_cast<int>(EngineSound::Horn::Musical)));
        return look;
    }

    std::vector<int> Write(const Live& live) {
        const EngineSound::State& sound = live.sound;
        const CarModel::Moves& moves = live.moves;
        const int flags = (sound.horn ? kHorn : 0) | (sound.reverse ? kReverse : 0) | (moves.flying ? kFlying : 0) | (moves.shifting ? kShifting : 0);
        return {static_cast<int>(sound.rpm), Hundredths(sound.throttle), Hundredths(sound.load), Hundredths(sound.fire), Hundredths(sound.starter), Hundredths(sound.pump), Hundredths(sound.boost), Hundredths(moves.speed),
                Hundredths(sound.slip), flags, Count(sound.clicks), Count(sound.starts), Count(sound.stops), Count(sound.shifts), Count(sound.crashes), Count(sound.landings), Hundredths(sound.crash), Hundredths(sound.landing),
                static_cast<int>(std::lround(moves.steer)), Hundredths(moves.power), moves.dial.gear, Hundredths(moves.gas), Hundredths(moves.brake)};
    }

    std::optional<Live> ReadLive(const std::vector<int>& numbers, const Look& look) {
        if (numbers.size() < kLive) return std::nullopt;
        Reader read{numbers};
        Live live;
        EngineSound::State& sound = live.sound;
        CarModel::Moves& moves = live.moves;
        sound.kind = look.kind;
        sound.idle = look.idle;
        sound.redline = look.redline;
        sound.tune = look.tune;
        sound.rpm = std::min(static_cast<float>(read.Next(0, 60000)), look.redline * 1.05f);
        for (float* part : {&sound.throttle, &sound.load, &sound.fire, &sound.starter, &sound.pump, &sound.boost}) *part = read.Share(0.0f, 1.0f);
        moves.speed = read.Share(-100.0f, 100.0f);
        sound.speed = std::fabs(moves.speed);
        sound.slip = read.Share(0.0f, 1.0f);
        const int flags = read.Next(0, 255);
        sound.horn = (flags & kHorn) != 0;
        sound.reverse = (flags & kReverse) != 0;
        moves.flying = (flags & kFlying) != 0;
        moves.shifting = (flags & kShifting) != 0;
        for (unsigned* count : {&sound.clicks, &sound.starts, &sound.stops, &sound.shifts, &sound.crashes, &sound.landings}) *count = read.Count();
        sound.crash = read.Share(0.0f, 1.0f);
        sound.landing = read.Share(0.0f, 1.0f);
        moves.steer = static_cast<float>(read.Next(-60, 60));
        moves.power = read.Share(0.0f, 1.0f);
        moves.dial.gear = read.Next(-1, 10);
        moves.dial.air = EngineSound::Kinds()[static_cast<std::size_t>(look.kind)].craft != Flight::Craft::None;
        moves.dial.speed = static_cast<int>(std::lround(sound.speed * 2.23694f));
        moves.gas = read.Share(0.0f, 1.0f);
        moves.brake = read.Share(0.0f, 1.0f);
        moves.spin = sound.rpm / std::max(look.redline, 1.0f);
        return live;
    }

    Live Between(const Live& from, const Live& to, float share) {
        share = std::clamp(share, 0.0f, 1.0f);
        Live live = to;
        const auto mix = [&](auto part, auto field) { live.*part.*field = Mix(from.*part.*field, to.*part.*field, share); };
        for (float EngineSound::State::*field : {&EngineSound::State::rpm, &EngineSound::State::throttle, &EngineSound::State::load, &EngineSound::State::fire, &EngineSound::State::boost, &EngineSound::State::speed, &EngineSound::State::slip}) mix(&Live::sound, field);
        for (float CarModel::Moves::*field : {&CarModel::Moves::speed, &CarModel::Moves::steer, &CarModel::Moves::power, &CarModel::Moves::spin, &CarModel::Moves::gas, &CarModel::Moves::brake}) mix(&Live::moves, field);
        return live;
    }
}
