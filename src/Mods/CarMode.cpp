#include "CarMode.hpp"
#include "CarInterior.hpp"
#include "CarRoad.hpp"
#include "CarShape.hpp"
#include "CarSim.hpp"
#include "CarWheel.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Emotes.hpp"
#include "EngineVoice.hpp"
#include "Flight.hpp"
#include "Game.hpp"
#include "HandMenu.hpp"
#include "MenuState.hpp"
#include "Motion.hpp"
#include "Palette.hpp"
#include "Scene.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace BloodedVR::CarMode {
    using namespace Game;

    namespace {
        using Scene::Pose;

        constexpr const char* kTitle = "Car Mode";
        constexpr float kMiles = 2.23694f;
        constexpr float kKilometres = 3.6f;
        constexpr float kFeet = 3.28084f;
        constexpr float kDegrees = 57.29578f;
        constexpr float kRadius = 0.17f;
        constexpr float kTilt = 25.0f;
        constexpr float kWalkedAway = 0.9f;
        constexpr float kStoodUp = 0.5f;
        constexpr float kScrape = 6.0f;
        constexpr float kYokeLock = 80.0f;
        constexpr float kDeepest = 400.0f;
        constexpr float kOthers[] = {0.0f, 0.35f, 0.65f, 1.2f};
        constexpr double kLongestStop = 15.0;
        constexpr double kLongestFile = 60.0;

        struct Look {
            Canvas::Colour accent{};
            float redline = 0.0f;
            bool gauge = true;
            bool yoke = false;

            bool operator==(const Look& other) const = default;
        };

        struct Display {
            Scene::Holder holder{false};
            Scene::Surface base{holder, false, 6};
            Scene::Surface readout{holder, false, 7};
            Scene::Surface needle{holder, false, 8};
            Scene::Surface spokes{holder, false, 9};
            Scene::Surface ring{holder, false, 10};
            Scene::Surface trim{holder, false, 11};
            Look look;
            CarShape::Dial dial;
            double painted = -10.0;
            double dialled = -10.0;

            bool Alive() const {
                return holder.Alive() && base.Alive() && readout.Alive() && needle.Alive() && spokes.Alive() && ring.Alive() && trim.Alive();
            }
        };

        struct Seat {
            Vector3 head{0, 0, 0};
            float yaw = 0.0f;
            bool set = false;
        };

        Mod* mod = nullptr;
        CarSim::Car car;
        CarSim::Setup setup;
        CarSim::Pedals pedals;
        CarRoad::Road road;
        CarWheel::Steering steering;
        EngineSound::Files files;
        std::unique_ptr<Display> display;
        Seat seat;
        std::array<double, 2> calm{};
        int picked = -1;
        float frame = 1.0f / 72.0f;
        double lastFrame = 0.0;
        double nextWake = 0.0;
        double startedAt = 0.0;
        double measuredAt = 0.0;
        float eyeHeight = 1.0f;
        float gap = 0.0f;
        Flight::Craft told = Flight::Craft::None;
        double stoppedAt = 0.0;
        bool sounding = false;
        bool greeted = false;
        bool warned = false;

        void LoadSounds(bool tell) {
            std::thread([tell] {
                EngineSound::Files found;
                const std::pair<const char*, EngineSound::Clip*> slots[] = {
                        {"start", &found.start}, {"idle", &found.idle}, {"drive", &found.drive}, {"stop", &found.stop}, {"horn", &found.horn}};
                const auto folder = Config::Folder() / "CarSounds";
                std::string names;
                for (const std::string& file : SoundBoard::Files(folder)) {
                    std::string name = std::filesystem::path(file).stem().string();
                    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    for (const auto& [slot, clip] : slots) {
                        if (name != slot || *clip) continue;
                        std::vector<float> samples = SoundBoard::Read(folder / file, kLongestFile);
                        float peak = 0.0f;
                        for (const float sample : samples) peak = std::max(peak, std::fabs(sample));
                        if (peak < 0.01f) continue;
                        for (float& sample : samples) sample *= 0.9f / peak;
                        *clip = std::make_shared<const std::vector<float>>(std::move(samples));
                        names += (names.empty() ? "" : ", ") + name;
                    }
                }
                Runtime::Post([found, names, tell] {
                    files = found;
                    if (tell) Runtime::Notify(kTitle, names.empty() ? "No files, put start, idle, drive, stop or horn in CarSounds" : "Loaded " + names);
                });
            }).detach();
        }

        void ReadSettings() {
            constexpr int own = EngineSound::kCars;
            const int wanted = Options::carEngine.Int();
            if (wanted != picked && wanted == own) LoadSounds(true);
            picked = wanted;
            if (wanted != own) setup.kind = wanted < own ? wanted : wanted - 1;
            else if (setup.kind >= own) setup.kind = 0;
            setup.files = wanted != own ? EngineSound::Files{} : files;
            setup.air.speed = Options::airSpeed.Float() / kMiles;
            setup.air.turning = Options::airTurning.Float();
            setup.files.driveRpm = Options::engineFileRpm.Float();
            setup.topSpeed = Options::carSpeed.Float() / kMiles;
            setup.seconds = Options::carSeconds.Float();
            setup.steering = Options::carSteering.Float();
            setup.grip = Options::carGrip.Float();
            setup.speeds = Options::carGears.Int();
            setup.idle = Options::engineIdle.Float();
            setup.redline = Options::engineRedline.Float();
            setup.starting = static_cast<CarSim::Starting>(Options::engineStart.Int());
            EngineSound::Tune& tune = setup.tune;
            tune.volume = Options::engineVolume.Float();
            tune.pitch = Options::enginePitch.Float();
            tune.exhaust = Options::engineExhaust.Float();
            tune.intake = Options::engineIntake.Float();
            tune.rattle = Options::engineRattle.Float();
            tune.pops = Options::enginePops.Float();
            tune.rough = Options::engineRough.Float();
            tune.tyres = Options::engineTires.Float();
            tune.muffler = static_cast<EngineSound::Muffler>(Options::engineMuffler.Int());
            tune.turbo = static_cast<EngineSound::Turbo>(Options::engineTurbo.Int());
            tune.horn = static_cast<EngineSound::Horn>(Options::engineHorn.Int());
        }

        void Sit(const Pose& head) {
            const Vector3 ahead = Scene::Turn(head.rotation, {0, 0, 1});
            const Vector3 up = Scene::Turn(head.rotation, {0, 1, 0});
            const Vector3 way = std::fabs(ahead.y) < 0.9f ? ahead : up * (ahead.y > 0.0f ? -1.0f : 1.0f);
            seat = {head.position, std::atan2(way.x, way.z) * kDegrees, true};
            steering.LetGo();
        }

        Pose WheelPlace() {
            const Quaternion heading = Scene::Euler(0.0f, seat.yaw, 0.0f);
            const Vector3 offset(0.0f, Options::carWheelLow.Float() * -0.01f, Options::carWheelFar.Float() * 0.01f);
            return {seat.head + Scene::Turn(heading, offset), heading * Scene::Euler(kTilt, 0.0f, 0.0f), 1.0f};
        }

        bool Winged() { return EngineSound::Kinds()[static_cast<std::size_t>(setup.kind)].craft != Flight::Craft::None; }

        CarWheel::Rim Rim() { return {kRadius * Options::carWheelSize.Float(), Winged() ? kYokeLock : Options::carLock.Float()}; }

        void Steer(float seconds) {
            const Pose head = Scene::RigHead();
            if (!seat.set) Sit(head);
            const Vector3 moved = head.position - seat.head;
            const bool gone = std::hypot(moved.x, moved.z) > kWalkedAway || std::fabs(moved.y) > kStoodUp;
            if (gone && !steering.Held()) Sit(head);
            const Pose wheel = WheelPlace();
            std::array<CarWheel::Hand, 2> hands;
            for (int side = 0; side < 2; ++side) {
                const Vector3 spot = wheel.Local(Scene::RigHand(side == 0)).position;
                hands[static_cast<std::size_t>(side)] = {spot.x, spot.y, -spot.z, Grip(side == 0)};
            }
            steering.Step(hands, Rim(), car.Speed(), seconds);
        }

        void ReadPedals() {
            const auto press = [](float raw) { return std::clamp((raw - 0.06f) / 0.86f, 0.0f, 1.0f); };
            const bool pointing = MenuState::panelOpen.load() || Emotes::Choosing();
            pedals.gas = pointing ? 0.0f : press(input.rawRightTrigger);
            pedals.brake = pointing ? 0.0f : press(input.rawLeftTrigger);
            pedals.wheel = steering.Share();
            const bool turned = Options::airPush.On() && car.Craft() != Flight::Craft::Helicopter;
            pedals.pull = turned ? -steering.Pull() : steering.Pull();
            pedals.horn = steering.Horn();
            pedals.neutral = pointing || HandMenu::IsOpen();
        }

        void KeepFromOthers() {
            input.now.leftTrigger = false;
            input.now.rightTrigger = false;
            if (steering.Held(0)) input.now.leftGrip = false;
            if (steering.Held(1)) input.now.rightGrip = false;
        }

        void Jolt(float strength, double now) {
            strength = std::clamp(strength * 2.0f * Options::carBuzz.Float(), 0.0f, 1.0f);
            for (int side = 0; side < 2; ++side) {
                Scene::Vibrate(side == 0, strength, 0.12f);
                calm[static_cast<std::size_t>(side)] = now + 0.12;
            }
        }

        void Buzz(double now) {
            const float strong = 2.0f * Options::carBuzz.Float();
            const EngineSound::State& sound = car.Sound();
            const float engine = sound.starter > 0.0f ? 0.12f : 0.02f + 0.1f * sound.load * car.Rpm() / std::max(car.Redline(), 1.0f);
            const float rumble = car.At() == CarSim::Stage::Off || car.At() == CarSim::Stage::Key ? 0.0f : engine + 0.3f * car.Shake();
            for (int side = 0; side < 2; ++side) {
                double& wait = calm[static_cast<std::size_t>(side)];
                const CarWheel::Pulse& pulse = steering.Feel(side);
                if (pulse.strength > 0.0f) {
                    Scene::Vibrate(side == 0, std::min(pulse.strength * strong, 1.0f), pulse.seconds);
                    wait = now + pulse.seconds;
                } else if (steering.Held(side) && now >= wait && rumble * strong > 0.01f) {
                    Scene::Vibrate(side == 0, std::min(rumble * strong, 1.0f), 0.05f);
                    wait = now + 0.045;
                }
            }
        }

        CarShape::Dial Reading() {
            const bool miles = Options::carUnit.Int() == 0;
            CarShape::Dial dial{static_cast<int>(std::lround(std::fabs(car.Speed()) * (miles ? kMiles : kKilometres))), car.Gear(), miles};
            if (car.Craft() == Flight::Craft::None) return dial;
            const Flight::Wings& wings = car.Wings();
            const Vector3 way = Scene::Turn(Scene::RigPose().rotation * Scene::Euler(0.0f, seat.yaw, 0.0f), {0, 0, 1});
            dial.air = true;
            dial.height = wings.Flying() ? static_cast<int>(std::lround(std::clamp(gap, 0.0f, kDeepest) * (miles ? kFeet : 1.0f))) : 0;
            dial.pitch = static_cast<int>(std::lround(wings.Pitch()));
            dial.bank = static_cast<int>(std::lround(wings.Bank()));
            dial.heading = (static_cast<int>(std::lround(std::atan2(way.x, way.z) * kDegrees)) + 360) % 360;
            return dial;
        }

        void ShowWheel(double now) {
            if (!display || !display->Alive()) {
                display.reset();
                display = std::make_unique<Display>();
                display->holder.AttachView();
                display->needle.Draw(CarShape::Needle());
            }
            const Pose wheel = WheelPlace();
            display->holder.SetScale(Rim().radius);
            display->holder.SetLocal(wheel.position, wheel.rotation);
            const Look look{Palette::Current().accent, car.Redline(), Options::carGauge.On(), Winged()};
            if (look != display->look && now - display->painted > 0.3) {
                display->look = look;
                display->painted = now;
                display->dialled = -10.0;
                display->base.Draw(CarShape::Base(look.accent, look.redline, look.gauge));
                display->ring.Draw(CarShape::Ring(look.yoke));
                display->spokes.Draw(CarShape::Spokes(look.accent, look.yoke));
                display->trim.Draw(CarShape::Trim(look.accent, look.yoke));
                display->needle.SetActive(look.gauge);
                display->readout.SetActive(look.gauge);
            }
            CarShape::Dial dial = Reading();
            dial.pitch = dial.bank = dial.heading = 0;
            if (display->look.gauge && (display->dialled < 0.0 || (dial != display->dial && now - display->dialled > 0.07))) {
                display->dial = dial;
                display->dialled = now;
                display->readout.Draw(CarShape::Readout(dial, display->look.accent));
            }
            const Quaternion turn = Scene::Euler(0.0f, 0.0f, -steering.Angle());
            const Vector3 slid(0.0f, 0.0f, Winged() ? -steering.Pull() * CarWheel::kTravel / Rim().radius : 0.0f);
            for (Scene::Surface* part : {&display->ring, &display->spokes, &display->trim}) part->SetLocal(slid, turn, {1, 1, 1});
            display->needle.SetLocal({0.0f, CarShape::kDialUp, CarShape::kDialBack - 0.01f}, Scene::Euler(0.0f, 0.0f, CarShape::NeedleTurn(car.Rpm(), car.Redline())), {1, 1, 1});
        }

        CarRoad::Body Measure(const Pose& rig) {
            const float size = std::isfinite(rig.scale) && rig.scale > 0.02f ? rig.scale : 1.0f;
            const Vector3 way = Flat(Scene::Turn(rig.rotation * Scene::Euler(0.0f, seat.yaw, 0.0f), {0, 0, 1}));
            const std::optional<BodyBox> box = player->Measure();
            const Vector3 centre = box ? box->centre : BodyPosition();
            const Vector3 velocity = Velocity();
            CarRoad::Body body;
            body.position = {centre.x, centre.y, centre.z};
            body.velocity = {velocity.x, velocity.y, velocity.z};
            body.ahead = {way.x, 0.0f, way.z};
            body.bottom = box ? box->extents.y : 0.4f * size;
            body.seat = Options::carSeat.Float() * size;
            body.size = size;
            return body;
        }

        void ShowInterior(double now) {
            if (!Options::carInterior.On()) {
                CarInterior::Hide();
                return;
            }
            if (now - measuredAt > 0.5) {
                measuredAt = now;
                const Pose rig = Scene::RigPose();
                const CarRoad::Body body = Measure(rig);
                eyeHeight = (rig.World().Point(seat.head).y - body.position.y + body.bottom + body.seat) / body.size;
            }
            CarInterior::State state;
            state.kind = setup.kind;
            state.seat = {seat.head, Scene::Euler(0.0f, seat.yaw, 0.0f), 1.0f};
            state.eyes = Scene::RigHead().position;
            state.height = eyeHeight;
            state.far = Options::carWheelFar.Float() * 0.01f;
            state.low = Options::carWheelLow.Float() * 0.01f;
            state.gas = pedals.gas;
            state.brake = pedals.brake;
            state.shifting = car.Shifting();
            state.power = std::clamp(car.Wings().Power(), 0.0f, 1.0f);
            state.spin = car.Rpm() / std::max(car.Redline(), 1.0f);
            state.dial = Reading();
            CarInterior::Show(state, now, frame);
        }

        bool Probe(const CarRoad::Spot& from, const CarRoad::Spot& way, float far, CarRoad::Hit& hit) {
            RaycastHit found;
            if (!FindWall({from.x, from.y, from.z}, {way.x, way.y, way.z}, found, far)) return false;
            hit = {found.distance, found.point.y, found.normal.y};
            return true;
        }

        void Touch(const CarRoad::Body& body, float delta, double now) {
            const CarRoad::Ride ride = road.Feel(body);
            if (ride.jumped) {
                car.Halt();
                road.Forget();
            }
            if (ride.crashed) {
                const unsigned before = car.Sound().crashes;
                car.Bump(ride.actual);
                if (car.Sound().crashes != before) Jolt(0.3f + 0.7f * car.Sound().crash, now);
            } else if (ride.scraping) {
                car.Bump(std::max(ride.actual, std::fabs(car.Speed()) - kScrape * delta));
            }
            if (ride.landed > 0.0f) {
                car.Land(ride.landed);
                Jolt(0.15f + 0.5f * ride.landed, now);
            }
        }

        float Below(const CarRoad::Body& body) {
            CarRoad::Hit floor;
            const bool found = Probe(body.position, {0.0f, -1.0f, 0.0f}, kDeepest, floor);
            return found ? std::max((floor.distance - body.bottom - body.seat) / body.size, 0.0f) : kDeepest;
        }

        CarRoad::Spot Wind(const CarRoad::Body& body) {
            const Flight::Wings& wings = car.Wings();
            CarRoad::Spot wanted = body.ahead * wings.Ahead();
            wanted.y = wings.Climb();
            return road.Fly(wanted);
        }

        void Explain() {
            const Flight::Craft craft = car.Craft();
            if (craft == std::exchange(told, craft) || craft == Flight::Craft::None) return;
            const bool copter = craft == Flight::Craft::Helicopter;
            Runtime::Notify(kTitle, copter ? "Right trigger goes up, left goes down, push the wheel to fly forward" : "Right trigger adds power, left takes it away, pull the wheel to climb");
        }

        void Drive(bool newFrame) {
            const double now = Runtime::Now();
            const float delta = DeltaTime();
            if (newFrame) {
                const auto passed = static_cast<float>(std::clamp(now - lastFrame, 0.002, 0.1));
                lastFrame = now;
                frame += (passed - frame) * 0.12f;
                ReadSettings();
                Steer(passed);
                ReadPedals();
                KeepFromOthers();
            }
            const bool away = Emotes::Dancing() || player->Climbing() || player->ViewLocked();
            CarSim::Pedals feet = pedals;
            feet.neutral = feet.neutral || away;
            if (away) {
                car.Halt();
                road.Forget();
            } else {
                Touch(Measure(Scene::RigPose()), delta, now);
            }
            feet.grounded = away || road.Grounded();
            if (!away && car.Craft() != Flight::Craft::None) gap = Below(Measure(Scene::RigPose()));
            feet.gap = away ? 0.0f : gap;
            car.Step(feet, setup, delta);
            if (!away) {
                if (newFrame) {
                    const float turn = car.Turning() * frame;
                    if (!Options::carTurnView.On()) seat.yaw += turn;
                    else if (std::fabs(turn) > 0.001f) player->Turn(turn);
                }
                const CarRoad::Body body = Measure(Scene::RigPose());
                const bool flying = car.Wings().Flying();
                const CarRoad::Spot next = flying ? Wind(body) : road.Drive(body, car.Speed(), car.Slip(), Probe, delta);
                SetVelocity({next.x, flying ? next.y - player->Gravity().y * delta : next.y, next.z});
            }
            if (!newFrame) return;
            Explain();
            Buzz(now);
            ShowInterior(now);
            ShowWheel(now);
        }

        void Play(bool newFrame) {
            const double now = Runtime::Now();
            const float others = kOthers[std::clamp(Options::engineShare.Int(), 0, 3)];
            EngineVoice::Set(car.Sound(), others, now);
            sounding = true;
            if (!newFrame) return;
            if (!SoundBoard::Awake() && now >= nextWake) {
                nextWake = now + 1.0;
                SoundBoard::Wake();
            }
            if (warned || others <= 0.0f || now - startedAt < 5.0) return;
            warned = true;
            if (!EngineVoice::Heard()) Runtime::Notify(kTitle, "Your voice chat is off, only you hear the engine");
        }

        void Quieten(bool newFrame) {
            car.Step({}, setup, DeltaTime());
            Play(newFrame);
            const bool done = car.At() == CarSim::Stage::Off && EngineVoice::Quiet();
            if (!done && Runtime::Now() - stoppedAt < kLongestStop) return;
            EngineVoice::Stop();
            sounding = false;
        }

        void Start() {
            startedAt = lastFrame = Runtime::Now();
            measuredAt = 0.0;
            nextWake = 0.0;
            seat = {};
            pedals = {};
            gap = 0.0f;
            told = Flight::Craft::None;
            road.Forget();
            steering.Reset();
            ReadSettings();
            car.Start(setup);
            if (car.Craft() == Flight::Craft::None && !std::exchange(greeted, true)) Runtime::Notify(kTitle, "Grip the wheel to steer, right trigger is gas, left trigger is brake");
        }

        void End() {
            stoppedAt = Runtime::Now();
            steering.LetGo();
            car.Stop();
            display.reset();
            CarInterior::Hide();
            const Vector3 velocity = Velocity();
            SetVelocity({0.0f, velocity.y, 0.0f});
        }
    }

    bool Driving() { return mod && mod->enabled.load(); }

    void ResetWheel() { seat.set = false; }

    void ReloadSounds() { LoadSounds(true); }

    void Tick(bool newFrame) {
        if (!Driving() && !sounding) return;
        try {
            if (Driving()) {
                Drive(newFrame);
                Play(newFrame);
            } else {
                Quieten(newFrame);
            }
        } catch (const std::exception& error) {
            Runtime::Notify(kTitle, error.what());
            if (Driving()) Runtime::SetEnabled(*mod, false, false);
            display.reset();
            CarInterior::Hide();
            EngineVoice::Stop();
            sounding = false;
        }
    }

    void Register() {
        mod = &Registry::AddToggle(Category::kCar, kTitle, "Grip the wheel to steer, right trigger is gas, left trigger brakes and reverses", {}, Start, End,
                                   {"Stick Walk", "Joystick Fly", "Head Fly", "Velo Fly", "Iron Man", "Up & Down", "Fly Towards Gun", "Web Shooters", "Climb Anywhere",
                                    "Spider Walk", "Pull Mod", "Bot Movement"});
        mod->remembered = false;
        mod->supported = [] { return HasMethod("GorillaLocomotion", "Turn", 4) && HasField("GorillaLocomotion", "headFollower"); };
    }
}
