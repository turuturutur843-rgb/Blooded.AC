#include "EngineSound.hpp"
#include "CarNoises.hpp"
#include "SoundParts.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::EngineSound {
    using namespace SoundParts;

    namespace {
        constexpr float kBlockSeconds = static_cast<float>(kBlock) * kStep;
        constexpr float kOpen = 0.19f;
        constexpr float kShut = 0.52f;
        constexpr float kBottom = 0.25f;
        constexpr float kInhale = 0.5f;
        constexpr float kInhaleLength = 0.28f;
        constexpr float kInhaleShut = 0.78f;
        constexpr float kEmptying = kStep / 0.0026f;
        constexpr float kHotSound = 560.0f;
        constexpr float kPipeSound = 470.0f;
        constexpr float kTailSound = 400.0f;
        constexpr float kRadiation = 0.0605f;
        constexpr float kGust = 0.2f;
        constexpr float kSpeaker = 0.0246f;
        constexpr std::array<float, kMostCylinders> kTrims{0.09f, -0.12f, 0.02f, 0.13f, -0.06f, -0.14f, 0.07f, 0.11f, -0.1f, 0.03f, -0.04f, 0.12f};
        constexpr std::array<float, kMostCylinders> kLengths{0.0f, 0.8f, -0.9f, 0.35f, -0.5f, 1.0f, -0.25f, 0.6f, -1.0f, 0.15f, 0.9f, -0.7f};

        struct Pipe {
            Tube<512> forth;
            Tube<512> back;
            int length = 1;
            float area = 1.0f;
            float keep = 1.0f;
            float soft = 1.0f;
            float steep = 0.0f;
            float shift = 0.0f;
            float ahead = 0.0f;
            float behind = 0.0f;

            void Set(float metres, float sound, float width, float loss, float cut, float sharpen) {
                length = std::clamp(static_cast<int>(metres / sound * static_cast<float>(kRate)), 2, 500);
                area = width;
                keep = loss;
                soft = Cut(cut);
                steep = sharpen * static_cast<float>(length);
            }

            float Arrive() {
                float value;
                if (steep > 0.0f) {
                    const float most = static_cast<float>(length) * 0.45f;
                    const float wish = std::clamp(steep * ahead, -most, most);
                    shift += std::clamp(wish - shift, -0.55f, 2.2f);
                    value = forth.Between(static_cast<float>(length) - shift);
                } else {
                    value = forth.Get(length);
                }
                ahead += (value - ahead) * soft;
                return ahead * keep;
            }

            float Return() {
                behind += (back.Get(length) - behind) * soft;
                return behind * keep;
            }
        };

        class Exhaust {
        public:
            float runners = 1.0f;
            float flow = 0.0f;

            void Set(const Kind& kind, Muffler muffler, float size, bool second) {
                constexpr float ratios[] = {0.0f, 0.4f, 1.0f, 2.2f};
                constexpr float cuts[] = {11000.0f, 5500.0f, 3400.0f, 1500.0f};
                constexpr float keeps[] = {0.97f, 0.92f, 0.86f, 0.74f};
                const int choice = static_cast<int>(muffler);
                const bool open = muffler == Muffler::Straight;
                const float length = (kind.pipe + (second ? kind.uneven : 0.0f)) * size;
                const float chamber = 1.8f * (1.0f + (kind.muffler - 1.0f) * ratios[choice]);
                const float tail = kind.tail * (second ? 1.11f : 1.0f) * size;
                pipes[0].Set(length * 0.42f, kPipeSound, 2.2f, 0.98f, 11000.0f, 0.9f);
                pipes[1].Set(0.16f * size, kPipeSound, open ? 1.8f : 2.8f, open ? 0.98f : 0.93f, open ? 8000.0f : 4200.0f, 0.0f);
                pipes[2].Set(length * 0.58f, kPipeSound, 1.8f, 0.96f, 10000.0f, 0.8f);
                pipes[3].Set(0.37f * size, kTailSound, chamber, keeps[choice], cuts[choice], 0.0f);
                pipes[4].Set(0.13f * size, kTailSound, 1.7f, 0.94f, 9000.0f, 0.0f);
                pipes[5].Set(0.22f * size, kTailSound, 1.0f + (chamber - 1.0f) * 0.8f, keeps[choice], cuts[choice], 0.0f);
                pipes[6].Set(tail, kTailSound, 1.7f, 0.95f, 10000.0f, 0.0f);
                mouthCut = Cut(0.64f * kTailSound / (6.28318531f * kind.mouth));
            }

            float Join(float gathered) {
                for (std::size_t i = 0; i < pipes.size(); ++i) {
                    arrived[i] = pipes[i].Arrive();
                    returned[i] = pipes[i].Return();
                }
                return 2.0f * (gathered + pipes[0].area * returned[0]) / (runners + pipes[0].area);
            }

            float Run(float entering) {
                pipes[0].forth.Put(entering - returned[0]);
                for (std::size_t i = 0; i + 1 < pipes.size(); ++i) {
                    const float near = pipes[i].area;
                    const float far = pipes[i + 1].area;
                    const float pressure = 2.0f * (near * arrived[i] + far * returned[i + 1]) / (near + far);
                    pipes[i].back.Put(pressure - arrived[i]);
                    pipes[i + 1].forth.Put(pressure - returned[i + 1]);
                }
                const float last = arrived.back();
                const float bounced = -0.62f * mouth.Run(last, mouthCut);
                pipes.back().back.Put(bounced);
                flow = last - bounced;
                return flow - open.Run(flow, kRadiation);
            }

        private:
            std::array<Pipe, 7> pipes;
            std::array<float, 7> arrived{};
            std::array<float, 7> returned{};
            Low mouth;
            Low open;
            float mouthCut = 0.1f;
        };

        struct Cylinder {
            Tube<256> out;
            Tube<256> back;
            Low wall;
            int length = 30;
            int bank = 0;
            float fire = 0.0f;
            float trim = 1.0f;
            float last = 0.0f;
            float charge = 0.0f;
            float pressure = 0.0f;
            float arrived = 0.0f;
        };

        std::array<float, kMostCylinders> Even(int count) {
            std::array<float, kMostCylinders> fire{};
            for (int i = 0; i < count; ++i) fire[i] = static_cast<float>(i) / static_cast<float>(count);
            return fire;
        }

        std::vector<Kind> MakeKinds() {
            constexpr std::array<int, kMostCylinders> single{};
            constexpr std::array<int, kMostCylinders> sides{0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1};
            return {
                {.name = "4 Cylinder", .about = "Small tuned street car", .cylinders = 4, .fire = Even(4), .bank = single, .idle = 850.0f, .redline = 7400.0f, .runner = 0.42f, .spread = 0.035f, .pipe = 3.1f,
                 .tail = 0.62f, .mouth = 0.028f, .muffler = 5.0f, .knock = 0.12f, .valves = 0.32f, .intake = 0.6f, .airbox = 128.0f, .rough = 0.9f, .gears = 0.08f, .crank = 245.0f, .teeth = 128.0f,
                 .catches = 0.75f, .response = 1.0f, .shift = 0.22f, .speeds = 6},
                {.name = "V6", .about = "Smooth sports car", .cylinders = 6, .fire = Even(6), .bank = sides, .idle = 720.0f, .redline = 7000.0f, .runner = 0.5f, .spread = 0.05f, .pipe = 2.8f, .uneven = 0.32f,
                 .other = 0.7f, .tail = 0.7f, .mouth = 0.029f, .muffler = 5.0f, .knock = 0.1f, .valves = 0.28f, .intake = 0.55f, .airbox = 112.0f, .rough = 0.9f, .gears = 0.07f, .crank = 225.0f, .teeth = 133.0f,
                 .catches = 0.8f, .response = 0.95f, .shift = 0.24f, .speeds = 6},
                {.name = "V8", .about = "Rumbling muscle car", .cylinders = 8, .fire = Even(8), .bank = {0, 1, 0, 1, 1, 0, 1, 0}, .idle = 680.0f, .redline = 6600.0f, .runner = 0.72f, .spread = 0.07f, .pipe = 2.7f,
                 .uneven = 0.26f, .other = 0.55f, .tail = 0.9f, .mouth = 0.034f, .muffler = 3.2f, .knock = 0.1f, .valves = 0.34f, .intake = 0.5f, .airbox = 96.0f, .rough = 1.5f, .gears = 0.07f, .crank = 205.0f,
                 .teeth = 153.0f, .catches = 0.85f, .response = 0.8f, .shift = 0.3f, .speeds = 6},
                {.name = "V10", .about = "Loud supercar", .cylinders = 10, .fire = {0.0f, 0.075f, 0.2f, 0.275f, 0.4f, 0.475f, 0.6f, 0.675f, 0.8f, 0.875f}, .bank = sides, .idle = 950.0f, .redline = 8700.0f,
                 .runner = 0.56f, .spread = 0.03f, .pipe = 2.1f, .uneven = 0.12f, .other = 0.75f, .tail = 0.48f, .mouth = 0.035f, .muffler = 2.6f, .knock = 0.08f, .valves = 0.3f, .intake = 0.62f, .airbox = 150.0f,
                 .rough = 0.8f, .gears = 0.1f, .crank = 240.0f, .teeth = 140.0f, .catches = 0.9f, .response = 1.35f, .shift = 0.12f, .speeds = 7},
                {.name = "V12", .about = "Screaming race car", .cylinders = 12, .fire = Even(12), .bank = sides, .idle = 950.0f, .redline = 9200.0f, .runner = 0.52f, .spread = 0.025f, .pipe = 2.0f, .uneven = 0.09f,
                 .other = 0.8f, .tail = 0.42f, .mouth = 0.033f, .muffler = 2.4f, .knock = 0.07f, .valves = 0.3f, .intake = 0.65f, .airbox = 165.0f, .rough = 0.6f, .gears = 0.14f, .crank = 265.0f, .teeth = 142.0f,
                 .catches = 1.0f, .response = 1.4f, .shift = 0.12f, .speeds = 7},
                {.name = "Rally Turbo", .about = "Burbling turbo with loud pops", .cylinders = 4, .fire = Even(4), .bank = {0, 0, 1, 1}, .idle = 900.0f, .redline = 7600.0f, .runner = 0.46f, .spread = 0.09f, .pipe = 2.5f,
                 .uneven = 0.75f, .other = 0.7f, .tail = 0.55f, .mouth = 0.034f, .muffler = 2.6f, .knock = 0.16f, .valves = 0.32f, .intake = 0.5f, .airbox = 105.0f, .turbo = 1.0f, .flutters = true, .rough = 1.7f,
                 .gears = 0.2f, .crank = 235.0f, .teeth = 126.0f, .catches = 0.8f, .response = 1.15f, .shift = 0.14f, .speeds = 6},
                {.name = "Diesel Truck", .about = "Big slow diesel with a whistle", .cylinders = 6, .fire = Even(6), .bank = single, .idle = 620.0f, .redline = 2700.0f, .runner = 0.6f, .spread = 0.05f, .pipe = 3.6f,
                 .tail = 1.5f, .mouth = 0.05f, .muffler = 3.4f, .knock = 1.0f, .valves = 0.5f, .intake = 0.35f, .airbox = 80.0f, .turbo = 0.8f, .rough = 0.8f, .gears = 0.12f, .crank = 165.0f, .teeth = 159.0f,
                 .catches = 1.2f, .response = 0.42f, .shift = 0.55f, .speeds = 8, .beeps = true},
                {.name = "Motorbike", .about = "High revving sports bike", .cylinders = 4, .fire = Even(4), .bank = single, .idle = 1250.0f, .redline = 13600.0f, .runner = 0.36f, .spread = 0.015f, .pipe = 0.95f,
                 .tail = 0.34f, .mouth = 0.024f, .muffler = 2.6f, .knock = 0.08f, .valves = 0.42f, .intake = 0.8f, .airbox = 190.0f, .rough = 0.7f, .gears = 0.16f, .crank = 300.0f, .teeth = 118.0f, .catches = 0.55f,
                 .response = 2.0f, .shift = 0.09f, .speeds = 6},
                {.name = "Chopper", .about = "Two big cylinders, potato potato", .cylinders = 2, .fire = {0.0f, 0.4375f}, .bank = {0, 1}, .idle = 820.0f, .redline = 5600.0f, .runner = 0.5f, .spread = 0.1f, .pipe = 1.1f,
                 .uneven = 0.18f, .other = 0.8f, .tail = 0.75f, .mouth = 0.026f, .muffler = 1.9f, .knock = 0.2f, .valves = 0.5f, .intake = 0.6f, .airbox = 120.0f, .rough = 1.8f, .gears = 0.08f, .crank = 260.0f,
                 .teeth = 102.0f, .catches = 0.65f, .response = 0.95f, .shift = 0.24f, .speeds = 5},
                {.name = "Electric", .about = "Quiet hum that turns into a whine", .cylinders = 0, .idle = 0.0f, .redline = 14000.0f, .rough = 0.0f, .gears = 0.0f, .crank = 0.0f, .teeth = 0.0f, .catches = 0.5f,
                 .response = 1.5f, .shift = 0.0f, .speeds = 1},
                {.name = "Propeller Plane", .about = "Small plane, easy to fly and to land", .cylinders = 6, .fire = Even(6), .bank = sides, .idle = 720.0f, .redline = 2700.0f, .runner = 0.45f, .spread = 0.06f, .pipe = 1.3f,
                 .uneven = 0.16f, .other = 0.8f, .tail = 0.5f, .mouth = 0.036f, .muffler = 1.9f, .knock = 0.16f, .valves = 0.45f, .intake = 0.4f, .airbox = 92.0f, .rough = 1.1f, .gears = 0.04f, .crank = 135.0f,
                 .teeth = 149.0f, .catches = 1.1f, .response = 0.6f, .shift = 0.0f, .speeds = 1, .craft = Flight::Craft::Plane},
                {.name = "Fighter Jet", .about = "Fastest, hold the trigger at full power for the afterburner", .cylinders = 0, .idle = 5200.0f, .redline = 15000.0f, .rough = 0.0f, .gears = 0.0f, .crank = 0.0f,
                 .teeth = 0.0f, .catches = 3.6f, .shift = 0.0f, .speeds = 1, .craft = Flight::Craft::Jet},
                {.name = "Helicopter", .about = "Goes straight up and hovers when you let go", .cylinders = 0, .idle = 3600.0f, .redline = 6000.0f, .rough = 0.0f, .gears = 0.0f, .crank = 0.0f, .teeth = 0.0f,
                 .catches = 4.2f, .shift = 0.0f, .speeds = 1, .craft = Flight::Craft::Helicopter},
            };
        }
    }

    const std::vector<Kind>& Kinds() {
        static const std::vector<Kind> kinds = MakeKinds();
        return kinds;
    }

    float Seconds(const Clip& clip) { return clip ? static_cast<float>(clip->size()) * kStep : 0.0f; }

    struct Synth::Parts {
        Dice dice;
        State aim;
        Kind kind;
        int chosen = -1;
        Muffler muffler = Muffler::Stock;
        float size = 0.0f;
        float curtain = 0.0f;

        float rpmFirst = 0.0f;
        float rpm = 0.0f;
        float throttle = 0.0f;
        float load = 0.0f;
        float boost = 0.0f;
        float speed = 0.0f;
        float slip = 0.0f;
        float revs = 0.0f;
        float phase = 0.0f;
        float drift = 0.0f;
        float urge = 0.0f;
        float sway = 0.0f;
        float wander = 1.0f;
        float alive = 0.0f;

        std::array<Cylinder, kMostCylinders> cylinders;
        std::array<Exhaust, 2> exhausts;
        std::array<Fade, 2> bang;
        int banks = 1;
        float runnerCut = 1.0f;
        float rasp = 0.0f;
        float spray = 0.0f;
        Low grit;
        Low gust;
        Band jet;
        Band airbox;
        Band plenum;
        Band throat;
        float pulled = 0.0f;
        Fade hit;
        std::array<Ring, 4> block;
        std::array<Ring, 3> valves;

        Low bass;
        float power = 0.0f;
        float gain = 1.0f;
        float target = 1.0f;

        std::array<Turner, 5> tones;
        Low hum;
        Turner blades;
        Low rumble;
        Low deep;
        Low roarLow;
        Low flicker;
        Band roar;
        Band hiss;
        Fade crackle;
        Low snap;

        Starter starter;
        Blower blower;
        Rubber rubber;
        Hooter hooter;
        Clunks clunks;
        Recording recording;
        float lifted = 10.0f;
        bool closed = false;
        float cooling = 0.0f;
        bool settling = false;

        Tube<2048> room;
        Low roomLeft;
        Low roomRight;
        Low floorLeft;
        Low floorRight;
        float energy = 0.0f;

        explicit Parts(std::uint32_t seed) {
            dice.state = seed ? seed : 1u;
            jet.Set(1100.0f, 0.4f);
        }

        void Configure() {
            const int next = std::clamp(aim.kind, 0, static_cast<int>(Kinds().size()) - 1);
            const float wanted = 1.0f / std::sqrt(std::clamp(aim.tune.pitch, 0.25f, 4.0f));
            if (next == chosen && muffler == aim.tune.muffler && std::fabs(wanted - size) < 0.001f) {
                curtain = std::min(curtain + 0.03f, 1.0f);
                return;
            }
            if (curtain > 0.0f && chosen >= 0) {
                curtain = std::max(curtain - 0.08f, 0.0f);
                return;
            }
            const bool fresh = next != chosen;
            chosen = next;
            muffler = aim.tune.muffler;
            size = wanted;
            kind = Kinds()[next];
            banks = 1;
            for (int i = 0; i < kind.cylinders; ++i) {
                Cylinder& cylinder = cylinders[i];
                banks = std::max(banks, kind.bank[i] + 1);
                cylinder.bank = kind.bank[i];
                const float metres = (kind.runner + kind.spread * 1.5f * kLengths[i]) * size;
                cylinder.length = std::clamp(static_cast<int>(metres / kHotSound * static_cast<float>(kRate)), 4, 250);
                if (!fresh) continue;
                cylinder.fire = kind.fire[i] + 0.002f + 0.0012f * kLengths[i];
                cylinder.trim = 1.0f + kTrims[i] * (0.6f + 0.6f * kind.rough);
                cylinder.charge = cylinder.pressure = cylinder.last = 0.0f;
            }
            for (int i = 0; i < banks; ++i) {
                exhausts[i].Set(kind, muffler, size, i == 1);
                exhausts[i].runners = static_cast<float>(std::count(kind.bank.begin(), kind.bank.begin() + kind.cylinders, i));
            }
            runnerCut = Cut(12000.0f);
            airbox.Set(kind.airbox / size, 2.2f);
            plenum.Set(kind.airbox * 3.4f / size, 2.0f);
            throat.Set(kind.airbox * 8.5f / size, 1.4f);
            const bool heavy = kind.knock > 0.5f;
            block[0].Set(heavy ? 390.0f : 510.0f, 0.0022f, 0.6f);
            block[1].Set(heavy ? 1080.0f : 1180.0f, 0.0019f, 0.8f);
            block[2].Set(heavy ? 1870.0f : 2150.0f, 0.0014f, 0.8f);
            block[3].Set(heavy ? 3150.0f : 3600.0f, 0.001f, 0.6f);
            valves[0].Set(2300.0f, 0.0006f, 0.8f);
            valves[1].Set(3900.0f, 0.0005f, 0.8f);
            valves[2].Set(6100.0f, 0.0004f, 0.6f);
        }

        void React(const State& next) {
            if (next.clicks != aim.clicks) {
                clunks.Strike(0.05f);
                clunks.Thud(0.02f, 0.002f);
            }
            if (next.starts != aim.starts) {
                recording.Start(next.files);
                cooling = 0.0f;
            }
            if (next.stops != aim.stops) {
                recording.Stop(next.files);
                cooling = kind.cylinders > 0 && !next.files.stop ? 7.0f : 0.0f;
                settling = kind.cylinders > 0 && !next.files.stop;
            }
            if (next.shifts != aim.shifts && kind.cylinders > 0) {
                clunks.Thud(0.03f, 0.003f);
                clunks.Strike(0.012f);
                if (load > 0.55f && revs > 0.55f && kind.shift < 0.2f && aim.tune.pops > 0.0f) Pop(0.7f + 0.5f * dice.Unit());
            }
            if (next.crashes != aim.crashes) clunks.Crash(next.crash);
            if (next.landings != aim.landings) clunks.Land(next.landing);
            aim = next;
        }

        void Pop(float strength) {
            if (aim.files.Loops()) return;
            bang[dice.Roll() % static_cast<unsigned>(banks)].Fire(strength, 0.0011f + 0.0016f * dice.Unit());
            clunks.Crack(strength * 0.4f, 0.004f + 0.007f * dice.Unit());
        }

        float Turbocharged() const {
            if (kind.cylinders == 0) return 0.0f;
            switch (aim.tune.turbo) {
                case Turbo::Off: return 0.0f;
                case Turbo::Own: return kind.turbo;
                default: return std::max(kind.turbo, 0.9f);
            }
        }

        void Block() {
            Configure();
            revs = std::clamp(rpm / std::max(aim.redline, 1.0f), 0.0f, 1.2f);
            drift += (dice.Bell() * 0.5f - drift) * (1.0f - std::exp(-kBlockSeconds * 9.0f));
            const float rough = kind.rough * aim.tune.rough;
            sway = std::clamp(std::pow(150.0f / std::max(rpm, 60.0f), 1.6f), 0.0f, 0.36f) * std::sqrt(4.0f / static_cast<float>(std::max(kind.cylinders, 1)));
            urge *= 0.99f;
            wander = 1.0f + (drift * 0.03f * rough + std::clamp(urge, -2.0f, 2.0f) * 0.02f) * (1.0f - Ease(revs * 3.0f)) * alive;
            rasp = Mix(0.4f, 0.09f, std::clamp(load + revs * 0.5f, 0.0f, 1.0f));
            spray = 0.3f * std::pow(4.0f / static_cast<float>(std::max(kind.cylinders, 2)), 1.6f) / (1.0f + 2.0f * load * revs);

            const bool shut = throttle < 0.07f;
            if (shut && !closed) lifted = 0.0f;
            closed = shut;
            lifted += kBlockSeconds;
            const float pops = kind.cylinders > 0 && kind.knock < 0.5f ? aim.tune.pops : 0.0f;
            if (pops > 0.0f && aim.fire > 0.0f) {
                if (closed && aim.fire > 0.5f && revs > 0.34f && lifted > 0.06f && dice.Unit() < 17.0f * pops * (0.6f + 0.4f * kind.rough) * revs * std::exp(-lifted / 0.85f) * kBlockSeconds) {
                    Pop((0.35f + 0.9f * dice.Unit() * dice.Unit()) * (0.45f + revs));
                }
                if (aim.fire < 0.5f && revs > 0.8f && dice.Unit() < 9.0f * pops * kBlockSeconds) Pop(0.4f + 0.5f * dice.Unit());
            }

            if (cooling > 0.0f) {
                cooling -= kBlockSeconds;
                if (rpm < 5.0f && dice.Unit() < 2.6f * kBlockSeconds * cooling / 7.0f) clunks.Tink(dice);
            }
            if (settling && rpm < 60.0f) {
                settling = false;
                clunks.Shudder();
            }

            if (kind.Turbine()) {
                alive += (aim.fire - alive) * 0.01f;
                const float push = kind.craft == Flight::Craft::Jet ? load : 0.3f;
                roar.Set(260.0f + 520.0f * push + 260.0f * boost, 0.45f);
                hiss.Set(2300.0f + 1500.0f * push, 0.6f);
                roar.Settle();
                hiss.Settle();
                if (boost > 0.2f && dice.Unit() < 55.0f * boost * kBlockSeconds) crackle.Fire(0.4f + 0.9f * dice.Unit(), 0.003f + 0.006f * dice.Unit());
            }

            const float effort = std::clamp(0.42f * revs + 0.58f * load * (0.45f + 0.55f * revs), 0.0f, 1.0f);
            const float coasting = 0.05f * std::min(rpm / std::max(aim.idle, 1.0f), 1.0f);
            const float wish = Mix(coasting, Mix(0.095f, 0.32f, std::pow(effort, 0.8f)), std::clamp(alive, 0.0f, 1.0f));
            target = rpm < 4.0f ? 0.0f : std::clamp(std::pow(wish / std::sqrt(power + 1.0e-9f), 0.86f), 0.05f, 160.0f);

            starter.Block(aim, kind);
            blower.Block(aim.files.Loops() ? 0.0f : Turbocharged(), boost, closed, aim.tune.turbo == Turbo::Flutter || (aim.tune.turbo == Turbo::Own && kind.flutters), dice);
            hooter.Block(aim, kind);
            clunks.Block();
            for (Ring& ring : block) ring.Settle();
            for (Ring& ring : valves) ring.Settle();
        }

        void Ignite(Cylinder& cylinder) {
            const float rough = kind.rough * aim.tune.rough;
            const bool fires = aim.fire > 0.0f && dice.Unit() < aim.fire;
            const float shake = Mix(0.24f * rough, 0.06f, std::clamp(load * 1.4f + revs * 0.6f, 0.0f, 1.0f));
            float charge = (0.085f + 0.06f * revs + 0.9f * load) * cylinder.trim * std::max(0.1f, 1.0f + shake * dice.Bell());
            if (load < 0.25f && dice.Unit() < 0.035f * rough) charge *= 0.3f;
            cylinder.charge = fires ? charge : 0.03f + 0.05f * revs;
            urge += std::clamp(cylinder.charge / (0.085f + 0.06f * revs + 0.9f * load) - 1.0f, -1.0f, 1.0f) * 0.5f;
            alive += ((fires ? 1.0f : 0.0f) - alive) * 0.16f;
            if (fires) hit.Fire(std::sqrt(charge) * (0.7f + 0.5f * dice.Unit()), kind.knock > 0.5f ? 0.00022f : 0.0003f);
        }

        float Combustion(float& side) {
            const float noise = grit.Run(dice.White(), 0.08f) * rasp;
            const float push = 0.34f * std::min(rpm / 6000.0f, 1.4f) * (0.12f + 0.6f * load);
            std::array<float, 2> joined{};
            for (int i = 0; i < kind.cylinders; ++i) {
                Cylinder& cylinder = cylinders[i];
                cylinder.arrived = cylinder.out.Get(cylinder.length);
                joined[cylinder.bank] += cylinder.arrived;
            }
            for (int i = 0; i < banks; ++i) joined[i] = exhausts[i].Join(joined[i]) + bang[i].Run() * (0.75f + noise);
            float suck = 0.0f;
            float tick = 0.0f;
            for (int i = 0; i < kind.cylinders; ++i) {
                Cylinder& cylinder = cylinders[i];
                float x = phase - cylinder.fire;
                if (x < 0.0f) x += 1.0f;
                if (x < cylinder.last) Ignite(cylinder);
                if (cylinder.last < kOpen && x >= kOpen) cylinder.pressure = cylinder.charge;
                if (cylinder.last < kShut && x >= kShut) tick += 0.6f + 0.5f * dice.Unit();
                if (cylinder.last < kInhaleShut && x >= kInhaleShut) tick += 0.8f + 0.5f * dice.Unit();
                float flow = 0.0f;
                float lift = 0.0f;
                if (x > kOpen && x < kShut) {
                    lift = std::min(1.0f, 1.5f * Hump((x - kOpen) / (kShut - kOpen)));
                    flow = lift * cylinder.pressure;
                    cylinder.pressure -= flow * kEmptying;
                    flow = (flow + lift * push * Hump((x - kBottom) * 4.0f)) * (1.0f + noise);
                }
                suck += Hump((x - kInhale) / kInhaleLength);
                const float wall = cylinder.wall.Run(cylinder.back.Get(cylinder.length), runnerCut);
                cylinder.out.Put(wall * Mix(0.9f, 0.35f, lift) + flow);
                cylinder.back.Put(joined[cylinder.bank] - cylinder.arrived);
                cylinder.last = x;
            }
            const float first = exhausts[0].Run(joined[0]);
            const float second = banks > 1 ? exhausts[1].Run(joined[1]) * kind.other : 0.0f;
            side = first - second;
            const float rush = std::fabs(exhausts[0].flow) + (banks > 1 ? std::fabs(exhausts[1].flow) : 0.0f);
            const float breath = jet.Run(gust.Run(dice.White(), kGust) * rush * std::min(rush, 1.5f)) * spray;

            const float drawn = suck * (0.1f + 0.9f * throttle) * (0.35f + 0.65f * revs) * (1.0f + 0.7f * noise);
            const float inhale = airbox.Run(drawn) * 0.9f + plenum.Run(drawn) * 1.5f + throat.Run(drawn) * 2.2f + (drawn - pulled) * 1.2f;
            pulled = drawn;

            const float blow = hit.Run() * (0.7f + noise) * (0.25f + kind.knock);
            float rattle = 0.0f;
            for (Ring& ring : block) rattle += ring.Run(blow);
            const float tap = tick * (0.55f + 0.45f * revs) * kind.valves;
            float taps = 0.0f;
            for (Ring& ring : valves) taps += ring.Run(tap);
            const float teeth = Sine(phase * 38.0f) * kind.gears * 0.02f * revs * (0.4f + 0.6f * load);

            const Tune& tune = aim.tune;
            return (first + second + breath) * tune.exhaust + inhale * 0.05f * kind.intake * tune.intake + (rattle * 0.0013f + taps * 0.0012f + teeth * 0.1f) * tune.rattle;
        }

        float Electric() {
            constexpr float orders[] = {4.0f, 8.0f, 11.0f, 24.0f, 36.0f};
            constexpr float levels[] = {0.5f, 0.42f, 0.3f, 0.3f, 0.11f};
            const float turns = rpm * aim.tune.pitch / 60.0f;
            float value = 0.0f;
            for (std::size_t i = 0; i < tones.size(); ++i) {
                const float hertz = turns * orders[i];
                const float audible = std::clamp((14000.0f - hertz) / 7000.0f, 0.0f, 1.0f) * std::clamp(hertz / 90.0f, 0.0f, 1.0f);
                value += Sine(tones[i].Run(hertz)) * levels[i] * audible;
            }
            const float body = hum.Run(tones[0].at * 2.0f - 1.0f, 0.11f) * 0.5f;
            const float push = 0.22f + 0.78f * std::max(load, 0.35f * (1.0f - Ease(throttle * 8.0f)) * revs);
            return (value + body * push) * push * (0.35f + 0.65f * revs) * 0.3f * Ease(rpm / 220.0f);
        }

        float Propeller() {
            const float turn = blades.Run(rpm * aim.tune.pitch / 60.0f * 2.0f);
            const float edge = 0.5f + 0.5f * Sine(turn);
            const float squared = edge * edge;
            const float bite = squared * squared * squared;
            const float air = roarLow.Run(dice.White(), 0.12f);
            return ((bite - 0.226f) * 0.75f + air * squared * 1.6f) * revs * revs * (0.35f + 0.65f * load);
        }

        float Jet() {
            const float sway = 1.0f + 0.004f * drift;
            const float whine = (420.0f + 3000.0f * revs) * aim.tune.pitch * sway;
            const float air = dice.White();
            const float tone = Sine(tones[0].Run(whine)) * 0.5f + Sine(tones[1].Run(whine * 1.187f)) * 0.34f + Sine(tones[2].Run(whine * 2.03f)) * 0.16f + Sine(tones[3].Run(whine * 0.251f)) * 0.3f;
            const float spin = Ease(revs * 3.2f);
            const float low = rumble.Run(air, 0.012f) * 5.5f;
            const float body = roar.Run(air) * 2.1f + deep.Run(low, 0.05f) * 1.5f;
            const float push = alive * (0.12f + 0.88f * load * load);
            const float burst = snap.Run(crackle.Run(), 0.12f) * low * 0.9f * boost;
            const float shake = 1.0f + 0.5f * boost * flicker.Run(air, 0.004f) * 9.0f;
            return tone * spin * 0.085f * (1.0f - 0.35f * load) + (body * shake * (1.0f + 0.7f * boost) + burst) * push * 0.42f + hiss.Run(air) * spin * (0.04f + 0.16f * load);
        }

        float Rotor() {
            const float share = revs;
            const float turn = blades.Run(12.2f * share * aim.tune.pitch);
            const float air = dice.White();
            const float slap = std::exp(-turn * 13.0f);
            const float thump = Sine(turn * 5.0f + 0.05f) * std::exp(-turn * 5.5f);
            const float strong = Ease(share * 1.3f) * (0.3f + 0.9f * load + std::min(speed, 30.0f) * 0.014f);
            const float chop = roar.Run(air) * 1.7f * slap + thump * 0.62f + rumble.Run(air, 0.02f) * 2.2f * (0.35f + slap);
            const float whine = (300.0f + 1750.0f * share) * aim.tune.pitch;
            const float turbine = Sine(tones[0].Run(whine)) * 0.4f + Sine(tones[1].Run(whine * 1.51f)) * 0.22f + Sine(tones[2].Run(whine * 0.127f)) * 0.3f;
            const float tail = tones[3].Run(68.0f * share) * 2.0f - 1.0f;
            return chop * strong * 1.15f + (turbine * 0.08f + deep.Run(tail, 0.08f) * 0.055f + hiss.Run(air) * 0.14f * alive) * Ease(share * 2.5f);
        }

        void Run(float* left, float* right, int frames) {
            constexpr float kQuick = 0.0019f;
            constexpr float kSlow = 0.00104f;
            for (int start = 0; start < frames; start += kBlock) {
                Block();
                const int end = std::min(start + kBlock, frames);
                const bool recorded = aim.files.Loops();
                const float volume = aim.tune.volume;
                for (int i = start; i < end; ++i) {
                    rpmFirst += (aim.rpm - rpmFirst) * kQuick;
                    rpm += (rpmFirst - rpm) * kQuick;
                    throttle += (aim.throttle - throttle) * kSlow;
                    load += (aim.load - load) * kSlow;
                    boost += (aim.boost - boost) * kSlow;
                    speed += (aim.speed - speed) * kSlow;
                    slip += (aim.slip - slip) * kSlow;

                    float side = 0.0f;
                    float engine = 0.0f;
                    float spin = rpm;
                    if (recorded) {
                        phase += rpm / 120.0f * kStep;
                        phase -= std::floor(phase);
                    } else if (kind.cylinders > 0) {
                        spin = rpm * (1.0f + sway * Sine(phase * static_cast<float>(kind.cylinders))) * wander;
                        phase += spin * aim.tune.pitch / 120.0f * kStep;
                        phase -= std::floor(phase);
                        const float raw = Combustion(side) + (kind.craft == Flight::Craft::Plane ? Propeller() : 0.0f);
                        const float felt = raw - bass.Run(raw, kSpeaker);
                        const float loud = felt * felt;
                        power += (loud - power) * (loud > power ? 0.0004f : 0.00016f);
                        gain += (target - gain) * 0.0012f;
                        engine = Soft((felt + bass.at * 0.6f) * gain * 1.5f * curtain) / 1.5f;
                        side *= gain * curtain;
                    } else if (kind.craft == Flight::Craft::Jet) {
                        engine = Soft(Jet() * aim.tune.exhaust * 1.5f) / 1.5f * curtain;
                    } else if (kind.craft == Flight::Craft::Helicopter) {
                        engine = Soft(Rotor() * aim.tune.exhaust * 1.5f) / 1.5f * curtain;
                    } else {
                        engine = Electric() * curtain;
                    }
                    const float value = engine + recording.Run(aim, rpm, revs, load) + starter.Run(spin, phase, dice) + blower.Run(dice) + clunks.Run(dice) + rubber.Run(speed, slip, dice) * aim.tune.tyres + hooter.Run();

                    room.Put(value);
                    const float wide = side * 0.12f;
                    const float l = value + wide + roomLeft.Run(room.Get(337) * 0.24f + room.Get(1103) * 0.13f, 0.28f);
                    const float r = value - wide + roomRight.Run(room.Get(461) * 0.24f + room.Get(1399) * 0.13f, 0.28f);
                    left[i] = Soft((l - floorLeft.Run(l, 0.0032f)) * volume);
                    right[i] = Soft((r - floorRight.Run(r, 0.0032f)) * volume);
                    energy += (std::fabs(left[i]) - energy) * 0.0003f;
                }
            }
        }
    };

    Synth::Synth(std::uint32_t seed) : parts(std::make_unique<Parts>(seed)) {}
    Synth::~Synth() = default;

    void Synth::Render(const State& state, float* left, float* right, int frames) {
        parts->React(state);
        parts->Run(left, right, frames);
    }

    bool Synth::Quiet() const { return parts->energy < 0.00002f && parts->cooling <= 0.0f && !parts->recording.Busy(); }
}
