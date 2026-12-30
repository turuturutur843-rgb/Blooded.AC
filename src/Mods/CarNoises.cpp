#include "CarNoises.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::EngineSound {
    using namespace SoundParts;

    namespace {
        constexpr float kBlockSeconds = static_cast<float>(kBlock) * kStep;

        struct Note {
            float hertz;
            float seconds;
        };

        constexpr Note kMusical[] = {{392.0f, 0.13f}, {392.0f, 0.13f}, {392.0f, 0.13f}, {523.3f, 0.36f}, {659.3f, 0.26f}, {392.0f, 0.13f},
                                     {392.0f, 0.13f}, {392.0f, 0.13f}, {523.3f, 0.36f}, {659.3f, 0.42f}, {0.0f, 0.3f}};

        float Clipped(const std::vector<float>& clip, double at) {
            const auto index = static_cast<std::size_t>(at);
            if (index + 1 >= clip.size()) return index < clip.size() ? clip[index] : 0.0f;
            return Mix(clip[index], clip[index + 1], static_cast<float>(at - static_cast<double>(index)));
        }

        float Once(const Clip& clip, double& at) {
            if (at < 0.0 || !clip) return 0.0f;
            const float value = Clipped(*clip, at);
            at += 1.0;
            if (at >= static_cast<double>(clip->size())) at = -1.0;
            return value;
        }

        float Looped(const std::vector<float>& clip, double& at, double step) {
            const double last = static_cast<double>(clip.size()) - 1.0;
            if (last < 8.0) return 0.0f;
            const double seam = std::min(last * 0.25, 0.15 * kRate);
            if (at >= last) at = seam + std::fmod(at - last, last - seam);
            float value = Clipped(clip, at);
            const double into = at - (last - seam);
            if (into > 0.0) {
                const float part = static_cast<float>(into / seam) * 0.25f;
                value = value * Sine(part + 0.25f) + Clipped(clip, into) * Sine(part);
            }
            at += step;
            return value;
        }
    }

    Starter::Starter() : rise(Rate(0.02f)), fall(Rate(0.13f)), follow(Rate(0.008f)), coast(Rate(0.17f)) {
        low.Set(1150.0f, 1.3f);
        high.Set(2700.0f, 1.6f);
    }

    void Starter::Block(const State& state, const Kind& now) {
        kind = &now;
        wish = state.files.start || now.teeth <= 0.0f ? 0.0f : state.starter;
        pumpWish = state.pump;
        low.Settle();
        high.Settle();
    }

    float Starter::Run(float rpm, float phase, Dice& dice) {
        level += (wish - level) * (wish > level ? rise : fall);
        pump += (pumpWish - pump) * rise;
        float value = 0.0f;
        if (level > 0.0008f) {
            motor += wish > 0.0f ? (rpm / 60.0f * kind->teeth - motor) * follow : -motor * coast;
            const float air = dice.White();
            const float turn = mesh.Run(motor);
            const float squeeze = 0.5f - 0.5f * Sine(phase * static_cast<float>(kind->cylinders));
            const float whine = Sine(turn) * 0.6f + Sine(2.0f * turn + 0.11f) * 0.5f + Sine(3.0f * turn + 0.3f) * 0.4f + Sine(4.0f * turn + 0.05f) * 0.24f + Sine(5.0f * turn + 0.35f) * 0.18f + Sine(7.0f * turn) * 0.1f;
            const float rough = whine * (0.85f + 1.6f * flutter.Run(air, 0.012f)) + air * 0.5f;
            value = (low.Run(rough) + high.Run(rough) * 0.7f + whine * 0.2f) * (0.5f + 0.8f * squeeze) * level * 0.13f;
        } else {
            motor = 0.0f;
        }
        if (pump > 0.0008f) {
            const float turn = humming.Run(372.0f);
            value += (Sine(turn) + 0.6f * Sine(2.0f * turn + 0.16f) + 0.35f * Sine(5.0f * turn) + dice.White() * 0.3f) * 0.014f * pump;
        }
        return value;
    }

    Blower::Blower() { air.Set(3000.0f, 0.9f); }

    void Blower::Block(float next, float pressure, bool closed, bool flutter, Dice& dice) {
        amount = next;
        boost = pressure;
        flutters = flutter;
        if (closed && !shut && boost > 0.3f && amount > 0.0f) {
            dumpTime = 0.0f;
            dump.Fire(boost, 0.1f + 0.16f * boost);
        }
        shut = closed;
        if (dump.level > 0.0f) {
            dumpTime += kBlockSeconds;
            air.Set(Mix(1500.0f, 4600.0f, std::exp(-dumpTime / 0.16f)), 0.8f);
            beat = flutters ? Ease(0.5f + 0.75f * Sine(dumpTime * 27.0f - 14.0f * dumpTime * dumpTime)) : 1.0f;
        } else {
            air.Set(2600.0f + 2600.0f * boost, 0.9f);
        }
        wander.Run(dice.White(), 0.05f);
        hertz = 1500.0f + 5600.0f * std::sqrt(std::max(boost, 0.0f)) + 260.0f * wander.at;
        air.Settle();
    }

    float Blower::Run(Dice& dice) {
        if (amount <= 0.0f) return 0.0f;
        const float hiss = air.Run(dice.White());
        if (dump.level > 0.0f) return hiss * dump.Run() * beat * amount * 0.7f;
        if (boost < 0.01f) return 0.0f;
        return (Sine(whistle.Run(hertz)) * 0.03f + hiss * 0.05f) * amount * boost * boost;
    }

    Rubber::Rubber() {
        roar.Set(780.0f, 0.6f);
        squeal.Set(1500.0f, 0.6f);
    }

    float Rubber::Run(float speed, float slip, Dice& dice) {
        const float fast = std::min(speed / 26.0f, 1.8f);
        if (fast < 0.004f && slip < 0.02f) return 0.0f;
        const float air = dice.White();
        const float low = road.Run(air, 0.045f);
        float value = roar.Run(low * 3.0f) * fast * std::sqrt(fast) * 0.12f + wind.Run(air, 0.02f) * fast * fast * 0.07f;
        if (slip > 0.02f) {
            const float drift = slow.Run(dice.White(), 0.0009f);
            const float jitter = quick.Run(dice.White(), 0.013f);
            const float hertz = (820.0f + 190.0f * slip) * (1.0f + 1.6f * drift + 0.32f * jitter);
            const float first = squeals[0].Run(hertz);
            const float second = squeals[1].Run(hertz * 1.217f);
            const float cry = Soft(1.9f * Sine(first) + 0.8f * Sine(2.0f * first + 0.08f)) + 0.6f * Soft(1.9f * Sine(second) + 0.8f * Sine(2.0f * second + 0.08f));
            value += squeal.Run(cry * (0.75f + 1.7f * jitter) + air * 0.55f) * std::min(slip, 1.0f) * 0.13f;
        }
        return value;
    }

    Hooter::Hooter() {
        bell[0].Set(2100.0f, 1.6f);
        bell[1].Set(3350.0f, 2.2f);
    }

    void Hooter::Block(const State& state, const Kind& kind) {
        own = state.files.horn;
        type = kind.beeps && state.tune.horn == Horn::Car ? Horn::Truck : state.tune.horn;
        if (state.horn && !pressed) {
            time = 0.0f;
            at = 0.0;
        }
        pressed = state.horn;
        beeping = kind.beeps && state.reverse;
        for (Band& band : bell) band.Settle();
    }

    float Hooter::Run() {
        constexpr float kCar = 0.0017f;
        constexpr float kTruck = 0.0004f;
        level += ((pressed ? 1.0f : 0.0f) - level) * (type == Horn::Truck ? kTruck : kCar);
        float value = 0.0f;
        beepTime = beeping ? beepTime + kStep : 0.0f;
        beepLevel += ((beeping && beepTime - std::floor(beepTime) < 0.5f ? 1.0f : 0.0f) - beepLevel) * 0.004f;
        if (beepLevel > 0.001f) value += Soft(2.0f * Sine(beep.Run(1240.0f))) * 0.055f * beepLevel;
        if (level < 0.0005f) return value;
        if (own) {
            const float sound = Once(own, at);
            if (at < 0.0) at = 0.0;
            return value + sound * level * 0.6f;
        }
        time += kStep;
        std::array<float, 3> tones{402.0f, 506.0f, 0.0f};
        float loud = 0.17f;
        float edge = 2.4f;
        if (type == Horn::Truck) {
            const float glide = 1.0f - 0.05f * std::max(1.0f - time / 0.12f, 0.0f);
            tones = {155.6f * glide, 185.0f * glide, 233.1f * glide};
            loud = 0.14f;
            edge = 3.4f;
        } else if (type == Horn::Ahooga) {
            const float beat = std::fmod(time, 1.25f);
            const float bend = beat < 0.34f ? Mix(210.0f, 330.0f, beat / 0.34f) : beat < 0.52f ? Mix(330.0f, 560.0f, (beat - 0.34f) / 0.18f) : Mix(560.0f, 230.0f, std::min((beat - 0.52f) / 0.43f, 1.0f));
            tones = {bend, bend * 2.02f, 0.0f};
            loud = 0.18f * Ease((0.95f - beat) / 0.03f);
            edge = 5.0f;
        } else if (type == Horn::Musical) {
            float whole = 0.0f;
            for (const Note& note : kMusical) whole += note.seconds;
            float into = std::fmod(time, whole);
            std::size_t index = 0;
            while (index + 1 < std::size(kMusical) && into >= kMusical[index].seconds) into -= kMusical[index++].seconds;
            const float hertz = kMusical[index].hertz;
            tones = {hertz, hertz * 1.26f, hertz * 0.5f};
            loud = hertz > 0.0f ? 0.14f * Ease(into / 0.012f) * Ease((kMusical[index].seconds - into) / 0.02f) : 0.0f;
            edge = 2.8f;
        }
        float reed = 0.0f;
        for (int i = 0; i < 3; ++i) {
            if (tones[i] <= 0.0f) continue;
            const float turn = notes[i].Run(tones[i]);
            reed += Soft(edge * (Sine(turn) + 0.45f * Sine(2.0f * turn + 0.13f) + 0.3f * Sine(3.0f * turn + 0.27f)));
        }
        return value + (reed * 0.42f + bell[0].Run(reed) * 0.9f + bell[1].Run(reed) * 0.7f) * loud * level;
    }

    Clunks::Clunks() : shudderKeep(Keep(0.11f)) {
        scraping.Set(1900.0f, 0.8f);
        cracking.Set(2300.0f, 0.55f);
        body[0].Set(68.0f, 0.05f, 1.0f);
        body[1].Set(151.0f, 0.032f, 0.9f);
        body[2].Set(305.0f, 0.016f, 0.7f);
        metal[0].Set(1720.0f, 0.018f, 0.6f);
        metal[1].Set(2890.0f, 0.013f, 0.5f);
        metal[2].Set(4630.0f, 0.008f, 0.35f);
    }

    void Clunks::Thud(float strength, float seconds) { thud.Fire(strength * kStep / seconds, seconds); }
    void Clunks::Strike(float strength) { struck += strength; }
    void Clunks::Crack(float strength, float seconds) { crack.Fire(strength, seconds); }

    void Clunks::Crash(float strength) {
        Thud(0.25f + 0.6f * strength, 0.012f);
        scrape.Fire(0.15f + 0.45f * strength, 0.09f + 0.12f * strength);
        Strike(0.1f + 0.35f * strength);
    }

    void Clunks::Land(float strength) {
        Thud(0.12f + 0.5f * strength, 0.02f);
        Strike(0.03f + 0.08f * strength);
    }

    void Clunks::Shudder() {
        shudder = 1.0f;
        shudderTime = 0.0f;
        Thud(0.05f, 0.004f);
    }

    void Clunks::Tink(Dice& dice) {
        metal[1].Set(2500.0f + 2600.0f * dice.Unit(), 0.028f, 0.5f);
        metal[1].Run(0.012f + 0.02f * dice.Unit());
    }

    void Clunks::Block() {
        for (Ring& ring : body) ring.Settle();
        for (Ring& ring : metal) ring.Settle();
        scraping.Settle();
        cracking.Settle();
    }

    float Clunks::Run(Dice& dice) {
        const float air = dice.White();
        const float kick = thud.Run() * (0.7f + 3.0f * rumble.Run(air, 0.06f));
        const float tap = struck;
        struck = 0.0f;
        float value = scraping.Run(air * scrape.Run()) * 0.8f + cracking.Run(air * crack.Run()) * 0.5f;
        for (Ring& ring : body) value += ring.Run(kick);
        for (Ring& ring : metal) value += ring.Run(tap);
        if (shudder > 0.001f) {
            shudderTime += kStep;
            shudder *= shudderKeep;
            value += Sine(9.0f * shudderTime) * (Sine(74.0f * shudderTime) + 0.4f * Sine(148.0f * shudderTime)) * shudder * 0.045f;
        }
        return value;
    }

    void Recording::Start(const Files& files) {
        startAt = files.start ? 0.0 : -1.0;
        stopAt = -1.0;
    }

    void Recording::Stop(const Files& files) {
        stopAt = files.stop ? 0.0 : -1.0;
        startAt = -1.0;
    }

    float Recording::Run(const State& state, float rpm, float revs, float load) {
        const Files& files = state.files;
        const bool starting = startAt >= 0.0 && files.start && startAt < static_cast<double>(files.start->size()) - 0.3 * kRate;
        constexpr float kIn = 0.00024f;
        constexpr float kOut = 0.0005f;
        const float wish = state.fire > 0.05f && !starting ? 1.0f : 0.0f;
        level += (wish - level) * (wish > level ? kIn : kOut);
        float value = (Once(files.start, startAt) + Once(files.stop, stopAt)) * 0.7f;
        if (level < 0.001f || !files.Loops()) return value;
        const float idle = std::max(state.idle, 200.0f);
        const float blend = files.idle && files.drive ? Ease((rpm / idle - 1.12f) / 0.9f) * 0.25f : files.drive ? 0.25f : 0.0f;
        const float strength = 0.4f + 0.6f * std::clamp(0.35f * revs + 0.75f * load, 0.0f, 1.0f);
        float loops = 0.0f;
        if (blend < 0.25f) loops += Looped(*files.idle, idleAt, std::clamp(rpm / idle, 0.4f, 4.0f) * state.tune.pitch) * Sine(blend + 0.25f) * 0.75f;
        if (blend > 0.0f) loops += Looped(*files.drive, driveAt, std::clamp(rpm / std::max(files.driveRpm, 300.0f), 0.2f, 5.0f) * state.tune.pitch) * Sine(blend) * strength;
        return value + loops * level * 0.8f;
    }
}
