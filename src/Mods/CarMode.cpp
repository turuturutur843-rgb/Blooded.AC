#include "CarMode.hpp"
#include "CarBody.hpp"
#include "CarCrowd.hpp"
#include "CarDash.hpp"
#include "CarDoor.hpp"
#include "CarItems.hpp"
#include "CarModel.hpp"
#include "CarParts.hpp"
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
        constexpr float kWalkedAway = 0.9f;
        constexpr float kStoodUp = 0.5f;
        constexpr float kScrape = 6.0f;
        constexpr float kYokeLock = 80.0f;
        constexpr float kDeepest = 400.0f;
        constexpr float kOthers[] = {0.0f, 0.35f, 0.65f, 1.2f};
        constexpr float kCarLoud[] = {0.0f, 0.5f, 1.0f, 1.6f};
        constexpr float kLowestFloor = 0.7f;
        constexpr float kSteerShown = 30.0f;
        constexpr float kMostSteer = 38.0f;
        constexpr float kSlowEnough = 1.5f;
        constexpr float kTooFar = 400.0f;
        constexpr double kLongestStop = 15.0;
        constexpr double kLongestFile = 60.0;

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
        CarModel model;
        CarDash dash;
        CarDoor door;
        CarModel::Design design;
        CarParts::Plan plan;
        CarModel::Design planned;
        const void* session = nullptr;
        Seat seat;
        std::array<double, 2> calm{};
        int picked = -1;
        float frame = 1.0f / 72.0f;
        double lastFrame = 0.0;
        double nextWake = 0.0;
        double startedAt = 0.0;
        double measuredAt = 0.0;
        float eyeHeight = 1.0f;
        float lift = 0.0f;
        float turned = 0.0f;
        float gap = 0.0f;
        Flight::Craft told = Flight::Craft::None;
        double stoppedAt = 0.0;
        bool sounding = false;
        bool greeted = false;
        bool hinted = false;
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
            setup.drift = Options::carDrift.On() ? Options::carAngle.Float() : 0.0f;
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

        Pose SeatPose() { return {seat.head, Scene::Euler(0.0f, seat.yaw, 0.0f), 1.0f}; }

        Pose WorldSeat() {
            const Pose rig = Scene::RigPose();
            return {rig.World().Point(seat.head), rig.rotation * Scene::Euler(0.0f, seat.yaw, 0.0f), rig.scale};
        }

        bool Shelled() { return Options::carBody.On() || Options::carOthers.On(); }

        bool Winged() { return EngineSound::Kinds()[static_cast<std::size_t>(setup.kind)].craft != Flight::Craft::None; }

        CarWheel::Rim Rim() { return {CarWheel::kRadius * Options::carWheelSize.Float(), Winged() ? kYokeLock : Options::carLock.Float()}; }

        Pose WheelPlace(const Pose& from) { return CarDash::Wheel(from, Options::carWheelFar.Float() * 0.01f, Options::carWheelLow.Float() * 0.01f, Rim().radius); }

        void Steer(float seconds) {
            const Pose head = Scene::RigHead();
            if (!seat.set) Sit(head);
            const Vector3 moved = head.position - seat.head;
            const bool gone = std::hypot(moved.x, moved.z) > kWalkedAway || std::fabs(moved.y) > kStoodUp;
            if (gone && !steering.Held()) {
                seat.head = head.position;
                steering.LetGo();
            }
            Pose wheel = WheelPlace(SeatPose());
            wheel.scale = 1.0f;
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

        float Height() { return Options::carSeat.Float() + (Shelled() ? CarBody::Raise(setup.kind) + lift : 0.0f); }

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
            body.seat = Height() * size;
            body.size = size;
            return body;
        }

        void Fit(double now) {
            if (door.Inside() && now - measuredAt > 0.5) {
                measuredAt = now;
                const Pose rig = Scene::RigPose();
                const CarRoad::Body body = Measure(rig);
                const float bare = (rig.World().Point(seat.head).y - body.position.y + body.bottom) / body.size;
                lift = std::max(kLowestFloor + CarBody::Under(setup.kind) - bare - Options::carSeat.Float() - CarBody::Raise(setup.kind), 0.0f);
                eyeHeight = bare + Height();
            }
            design.kind = setup.kind;
            design.accent = Palette::Current().accent;
            design.cabin = Options::carInterior.On();
            design.fit.bodied = Options::carBody.On();
            design.fit.far = Options::carWheelFar.Float() * 0.01f;
            design.fit.low = Options::carWheelLow.Float() * 0.01f;
            design.fit.floor = CarModel::Floor(setup.kind, Shelled(), eyeHeight, design.fit.floor);
        }

        CarModel::Moves Motion() {
            CarModel::Moves moves;
            moves.gas = pedals.gas;
            moves.brake = pedals.brake;
            moves.shifting = car.Shifting();
            moves.power = std::clamp(car.Wings().Power(), 0.0f, 1.0f);
            moves.spin = car.Rpm() / std::max(car.Redline(), 1.0f);
            moves.steer = std::clamp(steering.Share() * kSteerShown - car.Slide(), -kMostSteer, kMostSteer);
            moves.speed = car.Speed();
            moves.flying = car.Wings().Flying();
            moves.dial = Reading();
            return moves;
        }

        void Share(const Pose& world, const CarModel::Moves& moves) {
            if (!Options::carOthers.On() || !CarItems::Supported()) {
                CarItems::Remove();
                CarCrowd::Quit();
                return;
            }
            CarModel::Design wanted = design;
            wanted.fit.bodied = true;
            if (wanted != planned || plan.pieces.empty()) {
                planned = wanted;
                plan = CarParts::Make(wanted.kind, wanted.accent, wanted.fit);
            }
            turned = std::fmod(turned + moves.spin * 720.0f * frame, 360.0f);
            CarItems::Show(plan, world, turned, car.Speed());
            const auto loud = static_cast<std::size_t>(std::clamp(Options::engineShare.Int(), 0, 3));
            CarNote::Look look{wanted.kind, wanted.accent, wanted.fit, world.scale, Options::engineFrom.Int() == 1 && door.Inside(), car.Sound().idle, car.Redline(), setup.tune};
            look.tune.volume = std::min(look.tune.volume * kCarLoud[loud], 2.0f);
            CarCrowd::Share(look, {car.Sound(), moves}, CarItems::Ids());
        }

        void ShowCar(double now) {
            Fit(now);
            const bool outside = !door.Inside();
            const CarModel::Place place{outside ? door.Car() : SeatPose(), Scene::RigHead().position, outside};
            const CarModel::Moves moves = Motion();
            if (design.cabin || design.fit.bodied) model.Show(design, place, moves, now, frame);
            else model.Hide();
            const CarDash::Look look{design.accent, car.Redline(), Options::carGauge.On(), Winged()};
            const float slid = Winged() ? -steering.Pull() * CarWheel::kTravel / Rim().radius : 0.0f;
            dash.Show(look, place, WheelPlace(place.seat), {steering.Angle(), slid, car.Rpm(), moves.dial}, now);
            Share(outside ? door.Car() : WorldSeat(), moves);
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
                const CarRoad::Spot next = flying ? Wind(body) : road.Drive(body, car.Speed(), std::max(car.Slip(), std::clamp(std::fabs(car.Slide()) / 30.0f, 0.0f, 1.0f)), Probe, delta);
                SetVelocity({next.x, flying ? next.y - player->Gravity().y * delta : next.y, next.z});
            }
            if (!newFrame) return;
            Explain();
            Buzz(now);
            ShowCar(now);
        }

        const char* ButtonName() { return Options::carExit.Int() == 1 ? "the right stick" : "the left stick"; }

        bool ButtonPressed() {
            if (Options::carExit.Int() > 1 || HandMenu::IsOpen() || MenuState::panelOpen.load() || Emotes::Choosing()) return false;
            return input.Pressed(Options::carExit.Int() == 1 ? &Buttons::rightStick : &Buttons::leftStick);
        }

        void GetOut() {
            if (!road.Grounded() || car.Wings().Flying() || std::fabs(car.Speed()) > kSlowEnough) return Runtime::Notify(kTitle, "Stop the car first, then get out");
            const Pose world = WorldSeat();
            if (!door.Leave(world, CarDoor::For(setup.kind, eyeHeight - Height()))) return Runtime::Notify(kTitle, "There is no room to get out here");
            steering.LetGo();
            pedals = {};
            car.Halt();
            road.Forget();
            SetVelocity({0.0f, 0.0f, 0.0f});
            Runtime::Notify(kTitle, Options::carExit.Int() > 1 ? "You got out, press Get Out / Get In next to it to drive again" : std::string("You got out, click ") + ButtonName() + " next to it to get back in");
        }

        void GetIn() {
            if (!door.Near()) return Runtime::Notify(kTitle, "Go next to your car first");
            door.Enter();
        }

        void UseDoor() {
            if (door.Inside()) GetOut();
            else if (door.Outside()) GetIn();
        }

        void Wait(bool newFrame) {
            const double now = Runtime::Now();
            if (session != CarCrowd::Session() || Vector3::Distance(player->Head()->GetPosition(), door.Car().position) > kTooFar) {
                Runtime::Notify(kTitle, "You are too far away, your car is gone");
                Runtime::SetEnabled(*mod, false, false);
                return;
            }
            if (door.Step() && door.Inside()) {
                const Vector3 rig = Scene::Turn(Scene::RigPose().rotation, {0, 0, 1});
                Sit(Scene::RigHead());
                seat.yaw = door.Yaw() - std::atan2(rig.x, rig.z) * kDegrees;
                road.Forget();
            }
            CarSim::Pedals parked;
            parked.neutral = true;
            parked.brake = 1.0f;
            car.Step(parked, setup, DeltaTime());
            if (!newFrame) return;
            frame += (static_cast<float>(std::clamp(now - lastFrame, 0.002, 0.1)) - frame) * 0.12f;
            lastFrame = now;
            ReadSettings();
            ShowCar(now);
        }

        void Play(bool newFrame) {
            const double now = Runtime::Now();
            const bool mic = Options::engineFrom.Int() == 1 && door.Inside();
            const float others = mic ? kOthers[std::clamp(Options::engineShare.Int(), 0, 3)] : 0.0f;
            EngineVoice::Ear ear;
            if (!door.Inside()) ear = CarCrowd::Hear(door.Car().World().Point(Winged() ? Vector3(0.0f, -0.3f, 0.5f) : Vector3(0.3f, -0.5f, 1.2f)));
            EngineVoice::Set(car.Sound(), others, now, ear);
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
            session = CarCrowd::Session();
            design = {};
            door.Reset();
            road.Forget();
            steering.Reset();
            ReadSettings();
            car.Start(setup);
            if (car.Craft() == Flight::Craft::None && !std::exchange(greeted, true)) Runtime::Notify(kTitle, "Grip the wheel to steer, right trigger is gas, left trigger is brake");
            if (Options::carExit.Int() < 2 && !std::exchange(hinted, true)) Runtime::Notify(kTitle, std::string("Click ") + ButtonName() + " to get out of the car");
        }

        void Clear() {
            dash.Hide();
            model.Hide();
            CarItems::Remove();
            CarCrowd::Quit();
        }

        void End() {
            stoppedAt = Runtime::Now();
            steering.LetGo();
            car.Stop();
            Clear();
            if (!door.Inside()) return;
            const Vector3 velocity = Velocity();
            SetVelocity({0.0f, velocity.y, 0.0f});
        }

        bool Running() { return mod && mod->enabled.load(); }
    }

    bool Driving() { return Running() && door.Inside(); }

    void Door() {
        if (Running()) UseDoor();
        else Runtime::Notify(kTitle, "Turn on Car Mode first");
    }

    void ResetWheel() { seat.set = false; }

    void ReloadSounds() { LoadSounds(true); }

    void Tick(bool newFrame) {
        if (!Running() && !sounding) return;
        try {
            if (Running()) {
                if (newFrame && ButtonPressed()) UseDoor();
                if (door.Inside()) Drive(newFrame);
                else Wait(newFrame);
                if (Running()) Play(newFrame);
            } else {
                Quieten(newFrame);
            }
        } catch (const std::exception& error) {
            Runtime::Notify(kTitle, error.what());
            if (Running()) Runtime::SetEnabled(*mod, false, false);
            Clear();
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
