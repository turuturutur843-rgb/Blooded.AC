#include "CarSim.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::CarSim {
    using EngineSound::Kind;

    namespace {
        constexpr float kStarterHelp = 480.0f;
        constexpr float kReverse = 0.32f;
        constexpr float kTightest = 3.0f;
        constexpr float kSideways = 13.0f;
        constexpr float kFastestTurn = 150.0f;
        constexpr float kDegrees = 57.29578f;
        constexpr float kDriftSlow = 3.5f;
        constexpr float kDriftFast = 8.0f;

        float Mix(float from, float to, float amount) { return from + (to - from) * amount; }
        float Toward(float from, float to, float most) { return from + std::clamp(to - from, -most, most); }
        float Follow(float seconds, float time) { return 1.0f - std::exp(-seconds / std::max(time, 0.0001f)); }
        const Kind& KindOf(int index) { return EngineSound::Kinds()[std::clamp(index, 0, static_cast<int>(EngineSound::Kinds().size()) - 1)]; }
    }

    float Car::Random() {
        dice ^= dice << 13;
        dice ^= dice >> 17;
        dice ^= dice << 5;
        return static_cast<float>(dice >> 8) / 16777216.0f;
    }

    float Car::Reach(int number) const { return 1.03f * std::pow(static_cast<float>(std::clamp(number, 1, speeds)) / static_cast<float>(speeds), 0.85f); }

    float Car::WheelRpm() const {
        const float most = gear < 0 ? topSpeed * kReverse * 1.05f : topSpeed * Reach(std::max(gear, 1));
        return std::fabs(speed) / most * redline;
    }

    void Car::Start(const Setup& setup) {
        const Kind& kind = KindOf(setup.kind);
        craft = kind.craft;
        electric = kind.cylinders == 0 && craft == Flight::Craft::None;
        wings.Reset();
        stage = Stage::Key;
        clock = 0.0f;
        settled = false;
        rpm = 0.0f;
        throttle = load = boost = speed = turning = curving = slip = slide = flare = cut = shiftLeft = shiftWait = backing = blip = 0.0f;
        gear = 0;
        catchAt = kind.catches * Mix(0.82f, 1.22f, Random());
        if (setup.files.start) catchAt = std::max(EngineSound::Seconds(setup.files.start) - 0.45f, 0.05f);
        if (setup.starting == Starting::Quick) catchAt = std::min(catchAt, kind.Turbine() ? 1.2f : 0.32f);
        ++sound.starts;
        if (setup.starting != Starting::Silent) ++sound.clicks;
    }

    void Car::Stop() {
        if (stage == Stage::Off || stage == Stage::Stopping) return;
        const bool ran = stage == Stage::Running;
        stage = Stage::Stopping;
        clock = 0.0f;
        settled = false;
        speed = turning = slide = 0.0f;
        gear = 0;
        wings.Reset();
        ++sound.clicks;
        if (ran) ++sound.stops;
    }

    void Car::Halt() {
        speed = 0.0f;
        turning = 0.0f;
        slide = 0.0f;
        backing = 0.0f;
        wings.Reset();
        if (gear != 0) gear = 1;
    }

    void Car::Land(float hard) {
        sound.landing = std::clamp(hard, 0.05f, 1.0f);
        ++sound.landings;
    }

    void Car::Bump(float actual) {
        const float lost = std::fabs(speed) - std::max(actual, 0.0f);
        if (lost < 0.0f) return;
        if (lost > 3.5f) {
            sound.crash = std::clamp(lost / 16.0f, 0.1f, 1.0f);
            ++sound.crashes;
        }
        speed = std::copysign(std::max(actual, 0.0f), speed);
        wings.Bump(std::max(actual, 0.0f));
    }

    void Car::Shift(int next, const Kind& kind) {
        if (next == gear) return;
        blip = next > 0 && next < gear ? 1.0f : 0.0f;
        gear = next;
        shiftLeft = kind.shift;
        shiftWait = kind.shift + 0.42f;
        ++sound.shifts;
    }

    void Car::Drive(const Pedals& pedals, const Setup& setup, const Kind& kind, float seconds) {
        const float strongest = 1.83f * topSpeed / std::max(setup.seconds, 0.5f);
        const float gas = std::clamp(pedals.gas, 0.0f, 1.0f);
        const float brake = std::clamp(pedals.brake, 0.0f, 1.0f);
        const float share = speed / topSpeed;
        shiftLeft = std::max(shiftLeft - seconds, 0.0f);
        shiftWait = std::max(shiftWait - seconds, 0.0f);
        held = false;
        const auto coast = [&](float drag) { speed = Toward(speed, 0.0f, (0.5f + 2.6f * std::fabs(share)) * seconds * drag); };
        const auto slowDown = [&](float foot) { speed = Toward(speed, 0.0f, foot * (7.0f + strongest * 1.3f) * seconds); };
        if (pedals.neutral) {
            gear = 0;
            shiftLeft = shiftWait = backing = 0.0f;
            if (pedals.grounded && brake > 0.05f) slowDown(brake);
            else if (pedals.grounded) coast(1.0f);
            return;
        }
        if (gear == 0) {
            gear = 1;
            while (gear < speeds && WheelRpm() > redline * 0.7f) ++gear;
        }

        const bool still = std::fabs(speed) < 0.25f;
        if (gear > 0 && still && brake > 0.15f && gas < 0.1f) backing += seconds;
        else if (gear > 0) backing = 0.0f;
        if (backing > 0.3f) {
            backing = 0.0f;
            gear = -1;
            shiftLeft = 0.12f;
            ++sound.shifts;
        }
        if (gear < 0 && gas > 0.1f && speed > -0.3f) {
            gear = 1;
            shiftLeft = 0.12f;
            ++sound.shifts;
        }

        const bool backwards = gear < 0;
        const float push = backwards ? brake : gas;
        const float slow = backwards ? gas : brake;
        const float grade = speeds > 1 ? Mix(1.3f, 0.82f, static_cast<float>(std::max(gear, 1) - 1) / static_cast<float>(speeds - 1)) : 1.15f;
        if (!pedals.grounded) return;
        if (gas > 0.5f && brake > 0.5f && still && !backwards) {
            held = true;
            speed = 0.0f;
            slip = std::max(slip, 0.55f + 0.35f * gas);
            return;
        }
        if (slow > 0.05f) slowDown(slow);
        if (push > 0.03f && slow < 0.3f) {
            const float drag = backwards ? std::pow(std::fabs(share) / kReverse, 2.0f) : share * std::fabs(share);
            float force = push - drag;
            if (shiftLeft > 0.0f) force = std::min(force, 0.0f);
            if (force < 0.0f) force *= 0.45f;
            speed += (backwards ? -0.6f : 1.0f) * force * strongest * grade * seconds;
        } else if (slow <= 0.05f) {
            coast(electric ? 1.8f : 1.0f);
        }
        if (backwards) speed = std::min(speed, 0.0f);
        else if (speed < 0.0f) speed = std::min(speed + strongest * seconds, 0.0f);

        if (!backwards && speeds > 1 && shiftWait <= 0.0f && shiftLeft <= 0.0f) {
            const float wheels = WheelRpm() / redline;
            const float up = Mix(0.4f, 0.93f, std::pow(gas, 1.3f));
            if (gear < speeds && wheels > up) {
                Shift(gear + 1, kind);
            } else if (gear > 1) {
                const float down = std::min(Mix(0.24f, 0.56f, gas), 0.8f * up * Reach(gear - 1) / Reach(gear));
                if (wheels < down) Shift(gear - 1, kind);
            }
        }
        if (slow > 0.75f && std::fabs(share) > 0.3f) slip = std::max(slip, 0.5f * slow);
        if (!backwards && gas > 0.9f && speed > 0.4f && share < 0.13f && strongest > 5.0f) slip = std::max(slip, 0.4f);
    }

    void Car::Rev(const Pedals& pedals, const Kind& kind, float seconds) {
        const bool backwards = gear < 0;
        const float push = std::clamp(backwards ? pedals.brake : pedals.gas, 0.0f, 1.0f);
        throttle += (push - throttle) * Follow(seconds, 0.045f);
        if (electric) {
            rpm += (std::max(WheelRpm(), held ? redline * 0.3f * push : 0.0f) - rpm) * Follow(seconds, 0.05f);
            load += ((push > 0.03f ? push : 0.0f) - load) * Follow(seconds, 0.06f);
            return;
        }
        const float scale = redline / 7000.0f * kind.response;
        const bool shifting = shiftLeft > 0.0f;
        const bool free = held || !pedals.grounded || gear == 0;
        flare = std::max(flare - seconds / 0.42f, 0.0f);
        cut = std::max(cut - seconds, 0.0f);
        const float hold = std::clamp((idle - rpm) / (idle * 0.22f), 0.0f, 1.0f) * 0.3f + flare * 0.5f;
        float work = std::max(throttle, hold);
        if (rpm > redline * 0.992f && throttle > 0.2f && cut <= 0.0f) cut = 0.055f;
        if (cut > 0.0f) work = 0.0f;
        const float spin = (work * 15500.0f - (1050.0f + 3900.0f * rpm / redline) * (rpm > idle * 0.98f ? 1.0f : 0.25f)) * scale;
        const float wheels = WheelRpm();
        if (free) {
            const float most = held ? redline * Mix(0.35f, 0.82f, push) : redline * 1.01f;
            rpm += (rpm > most && spin > 0.0f ? -spin * 0.4f : spin) * seconds;
            load += (work * 0.62f - load) * Follow(seconds, 0.04f);
        } else if (shifting) {
            const float target = std::max(wheels, idle);
            rpm += (target - rpm) * Follow(seconds, std::max(kind.shift * 0.36f, 0.03f));
            load += ((blip > 0.0f ? 0.5f : kind.shift > 0.2f ? 0.22f : 0.05f) - load) * Follow(seconds, 0.03f);
        } else {
            const float launch = idle + (redline - idle) * 0.4f * push;
            const bool sliding = std::abs(gear) == 1 && wheels < launch && push > 0.03f;
            const float target = sliding ? Mix(launch, wheels, std::clamp(wheels / launch, 0.0f, 1.0f) * 0.5f) : wheels;
            if (target > idle * 1.02f) rpm += (target - rpm) * Follow(seconds, sliding ? 0.11f : 0.045f);
            else rpm += spin * seconds;
            const float cruising = push > 0.03f ? Mix(0.12f, 1.0f, push) : 0.0f;
            load += ((cut > 0.0f ? 0.0f : std::max(cruising, rpm < idle * 1.2f ? 0.09f + flare * 0.4f : 0.0f)) - load) * Follow(seconds, 0.05f);
        }
        if (!shifting) blip = 0.0f;
        rpm = std::clamp(rpm, idle * 0.55f, redline * 1.02f);
        const float wanted = throttle * std::clamp((rpm / redline - 0.22f) / 0.4f, 0.0f, 1.0f) * (free ? 0.55f : 1.0f);
        boost += (wanted - boost) * Follow(seconds, wanted > boost ? 0.5f : 0.2f);
    }

    void Car::Steer(const Pedals& pedals, const Setup& setup, float seconds) {
        const float amount = std::clamp(pedals.wheel, -1.0f, 1.0f);
        const float bend = std::copysign(std::pow(std::fabs(amount), 1.3f), amount) * setup.steering / kTightest;
        const float squared = speed * speed;
        const float limit = kSideways * std::max(setup.grip, 0.1f) / std::max(squared, 1.0f);
        const float asked = std::fabs(bend) / limit;
        const float curve = asked > 1.0f ? std::copysign(limit * (1.0f + 0.12f * std::min(asked - 1.0f, 1.5f)), bend) : bend;
        const float wanted = pedals.grounded ? std::clamp(speed * curve * kDegrees, -kFastestTurn, kFastestTurn) : turning * 0.96f;
        turning += (wanted - turning) * Follow(seconds, 0.06f);
        if (pedals.grounded && asked > 1.05f && std::fabs(speed) > 3.5f) slip = std::max(slip, std::clamp(0.25f + (asked - 1.05f) * 0.6f, 0.0f, 1.0f));
    }

    void Car::Slide(const Pedals& pedals, const Setup& setup, float seconds) {
        const float before = slide;
        const float wheel = std::clamp(pedals.wheel * setup.steering, -1.0f, 1.0f);
        const float pace = std::clamp((speed - kDriftSlow) / (kDriftFast - kDriftSlow), 0.0f, 1.0f);
        const float push = std::clamp(std::max(pedals.gas, pedals.brake * 0.8f), 0.0f, 1.0f);
        const bool sliding = setup.drift > 0.0f && pedals.grounded && gear > 0 && pace > 0.0f && (std::fabs(wheel) > 0.2f || std::fabs(slide) > 8.0f);
        const float bend = std::copysign(std::pow(std::fabs(wheel), 0.8f), wheel);
        const float wanted = sliding ? setup.drift * pace * bend * Mix(0.15f, 1.0f, push) : 0.0f;
        slide += (wanted - slide) * Follow(seconds, std::fabs(wanted) > std::fabs(slide) ? 0.28f : 0.4f);
        if (std::fabs(slide) < 0.05f && wanted == 0.0f) slide = 0.0f;
        const float share = std::clamp(std::fabs(slide) / 30.0f, 0.0f, 1.0f);
        if (share > 0.2f) slip = std::max(slip, share);
        speed = Toward(speed, 0.0f, share * 2.2f * seconds);
        turning = std::clamp(turning + (slide - before) / std::max(seconds, 0.001f), -kFastestTurn, kFastestTurn);
    }

    void Car::Fly(const Pedals& pedals, const Setup& setup, float seconds) {
        const float gas = pedals.neutral ? 0.0f : std::clamp(pedals.gas, 0.0f, 1.0f);
        const float brake = pedals.neutral ? 0.0f : std::clamp(pedals.brake, 0.0f, 1.0f);
        wings.Step(craft, {gas, brake, std::clamp(pedals.wheel, -1.0f, 1.0f), std::clamp(pedals.pull, -1.0f, 1.0f), pedals.gap}, setup.air, seconds);
        speed = wings.Speed();
        turning = wings.Turning();
        gear = 1;
        const float power = std::clamp(wings.Power(), 0.0f, 1.0f);
        const float share = craft == Flight::Craft::Helicopter ? 0.8f + 0.2f * power : std::pow(power, 0.8f);
        throttle += (power - throttle) * Follow(seconds, 0.12f);
        load += (Mix(0.12f, 1.0f, power) - load) * Follow(seconds, 0.12f);
        boost += (wings.Burner() - boost) * Follow(seconds, 0.05f);
        rpm += (Mix(idle, redline, share) - rpm) * Follow(seconds, craft == Flight::Craft::Plane ? 0.25f : 0.5f);
    }

    void Car::Step(const Pedals& pedals, const Setup& setup, float seconds) {
        const Kind& kind = KindOf(setup.kind);
        seconds = std::clamp(seconds, 0.0f, 0.1f);
        const bool own = kind.craft != Flight::Craft::None;
        idle = setup.idle > 0.0f && kind.cylinders > 0 && !own ? setup.idle : kind.idle;
        redline = std::max(setup.redline > 0.0f && !own ? setup.redline : kind.redline, idle * 1.8f + 100.0f);
        speeds = kind.speeds > 1 ? std::clamp(setup.speeds > 0 ? setup.speeds : kind.speeds, 1, 10) : 1;
        topSpeed = std::max(setup.topSpeed, 1.0f);
        if (kind.craft != craft) wings.Reset();
        craft = kind.craft;
        electric = kind.cylinders == 0 && craft == Flight::Craft::None;
        const bool turbine = kind.Turbine();
        clock += seconds;
        slip = std::max(slip - seconds / 0.22f, 0.0f);
        sound.pump = 0.0f;
        sound.starter = 0.0f;
        const bool silent = setup.starting == Starting::Silent;
        switch (stage) {
            case Stage::Off:
                rpm = 0.0f;
                sound.fire = 0.0f;
                break;
            case Stage::Key: {
                const float wait = silent || setup.files.start ? 0.0f : setup.starting == Starting::Quick ? 0.06f : electric ? 0.35f : 0.55f;
                sound.pump = electric || turbine || silent || setup.files.start ? 0.0f : 1.0f;
                sound.fire = 0.0f;
                if (clock < wait) break;
                clock = 0.0f;
                stage = silent || electric ? Stage::Running : Stage::Cranking;
                if (stage == Stage::Running) {
                    if (!silent) ++sound.clicks;
                    rpm = idle;
                    settled = true;
                    sound.fire = electric ? 0.0f : 1.0f;
                }
                break;
            }
            case Stage::Cranking: {
                sound.starter = setup.files.start || turbine ? 0.0f : 1.0f;
                if (turbine) rpm = idle * std::pow(std::clamp(clock / catchAt, 0.0f, 1.0f), 1.4f);
                else rpm += (kind.crank - rpm) * Follow(seconds, 0.07f);
                sound.fire = turbine ? std::clamp(clock / catchAt * 2.0f - 0.8f, 0.0f, 1.0f) : clock > catchAt * 0.78f ? 0.22f : 0.0f;
                load = turbine ? 0.12f : 0.4f;
                if (clock < catchAt) break;
                stage = Stage::Running;
                clock = 0.0f;
                flare = turbine ? 0.0f : 1.0f;
                break;
            }
            case Stage::Running:
                if (electric || turbine) {
                    settled = true;
                    sound.fire = turbine ? 1.0f : sound.fire;
                } else if (!settled) {
                    sound.fire = std::min(0.45f + clock * 3.5f, 1.0f);
                    if (rpm < kStarterHelp && clock < 0.35f && !setup.files.start) {
                        sound.starter = 1.0f;
                        rpm += 900.0f * seconds;
                    }
                    if (clock > 0.55f) settled = true;
                }
                break;
            case Stage::Stopping: {
                sound.fire = 0.0f;
                throttle = load = boost = slip = 0.0f;
                rpm -= (turbine ? idle * 0.22f + rpm * 0.35f : idle * 1.25f + rpm * 0.9f) * seconds;
                if (electric) rpm = 0.0f;
                if (rpm <= 25.0f) {
                    rpm = 0.0f;
                    stage = Stage::Off;
                }
                break;
            }
        }
        if (stage == Stage::Running) {
            Pedals now = pedals;
            if (!settled) now.gas = now.brake = 0.0f;
            if (craft != Flight::Craft::None && settled) {
                Fly(now, setup, seconds);
            } else {
                if (settled) Drive(now, setup, kind, seconds);
                Rev(now, kind, seconds);
                turning = curving;
                Steer(now, setup, seconds);
                curving = turning;
                Slide(now, setup, seconds);
            }
            if (!electric && settled && craft == Flight::Craft::None) sound.fire = cut > 0.0f || (shiftLeft > 0.0f && blip <= 0.0f && throttle > 0.3f && kind.shift < 0.2f) ? 0.12f : 1.0f;
        }
        sound.kind = std::clamp(setup.kind, 0, static_cast<int>(EngineSound::Kinds().size()) - 1);
        sound.idle = idle;
        sound.redline = redline;
        sound.rpm = rpm;
        sound.throttle = throttle;
        sound.load = std::clamp(load, 0.0f, 1.0f);
        sound.boost = std::clamp(boost, 0.0f, 1.0f);
        sound.speed = std::fabs(speed) * (wings.Flying() ? 0.75f : 1.0f);
        sound.slip = std::clamp(slip, 0.0f, 1.0f);
        sound.horn = pedals.horn;
        sound.reverse = gear < 0 && stage == Stage::Running;
        sound.tune = setup.tune;
        sound.files = setup.files;
    }
}
