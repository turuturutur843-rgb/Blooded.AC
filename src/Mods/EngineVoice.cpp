#include "EngineVoice.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <map>
#include <mutex>
#include <type_traits>

namespace BloodedVR::EngineVoice {
    namespace {
        constexpr int kRate = 48000;
        constexpr std::uint64_t kRing = 1u << 15;
        constexpr int kPart = 96;
        constexpr int kPaths = 2;
        constexpr double kStale = 0.4;
        constexpr double kBehind = 3840.0;
        constexpr double kCatchUp = 0.004;
        constexpr float kFade = 1.0f / 480.0f;
        constexpr float kRise = 0.002f;
        constexpr float kFall = 0.03f;
        constexpr float kFullEngine = 0.16f;
        constexpr float kMostEngine = 1.6f;
        constexpr float kUnderVoice = 0.12f;
        constexpr float kDuck = 0.02f;
        constexpr float kReturn = 0.4f;
        constexpr float kPause = 0.45f;
        constexpr float kUsualVoice = 4e-4f;
        constexpr float kSoftVoice = 2.5e-5f;
        constexpr float kLoudVoice = 3.2e-2f;
        constexpr float kAboveNoise = 4.0f;
        constexpr float kAboveEcho = 8.0f;
        constexpr float kSofterThanVoice = 5e-7f;
        constexpr float kVoiceBand = 400.0f;
        constexpr float kNearby = 3.0f;
        constexpr float kFading = 55.0f;
        constexpr float kSilent = 95.0f;
        constexpr float kMostPan = 0.8f;
        constexpr float kRemoteFade = 0.05f;

        std::mutex lock;
        EngineSound::State shared;
        std::shared_ptr<EngineSound::Synth> current;
        double updated = -10.0;

        std::atomic<float> gain{0.0f};
        std::atomic<bool> quiet{true};
        std::atomic<bool> heard{false};
        std::atomic<float> gateOpen{3.162e-6f};
        std::atomic<float> gateClose{1e-6f};
        std::atomic<float> gateHold{0.5f};
        std::atomic<float> playing{0.0f};
        std::array<std::atomic<float>, kRing> ring;
        std::atomic<std::uint64_t> written{0};

        struct Band {
            std::array<float, 2> before{};
            std::array<float, 2> kept{};

            float Pass(float value, float keep) {
                for (std::size_t i = 0; i < 2; ++i) {
                    kept[i] = keep * (kept[i] + value - before[i]);
                    before[i] = value;
                    value = kept[i];
                }
                return value;
            }
        };

        float Keep(int rate) { return 1.0f / (1.0f + 6.2831853f * kVoiceBand / static_cast<float>(rate)); }

        struct Speaker {
            EngineSound::State state;
            std::shared_ptr<EngineSound::Synth> synth;
            std::array<float, kPart> left{};
            std::array<float, kPart> right{};
            std::array<float, 2> before{};
            double updated = -10.0;
            double place = 0.0;
            float level = 0.0f;
            float wanted = 0.0f;
            Band band;
            Ear ear;
        };
        Speaker speaker;
        Ear localEar;

        struct RemoteSource {
            EngineSound::State state;
            std::shared_ptr<EngineSound::Synth> synth;
            Ear ear;
            double updated = -10.0;
        };
        std::map<std::uint32_t, RemoteSource> others;

        struct RemoteSpeaker {
            RemoteSource source;
            std::array<float, kPart> left{};
            std::array<float, kPart> right{};
            std::array<float, 2> before{};
            double place = 0.0;
            float level = 0.0f;
            float wanted = 0.0f;
            Ear ear;

            void Take(const RemoteSource& next) {
                if (source.synth != next.synth) {
                    left = right = {};
                    before = {};
                    place = kPart;
                    level = 0.0f;
                    ear = next.ear;
                }
                source = next;
            }

            void Render() {
                before = {left.back(), right.back()};
                source.synth->Render(source.state, left.data(), right.data(), kPart);
                for (int i = 0; i < kPart; ++i) {
                    level += (wanted - level) * 0.002f;
                    left[static_cast<std::size_t>(i)] *= level;
                    right[static_cast<std::size_t>(i)] *= level;
                }
            }

            std::array<float, 2> Next(double step) {
                while (place >= kPart) {
                    place -= kPart;
                    Render();
                }
                const auto index = static_cast<std::size_t>(place);
                const auto part = static_cast<float>(place - static_cast<double>(index));
                const float first = index > 0 ? left[index - 1] : before[0];
                const float second = index > 0 ? right[index - 1] : before[1];
                place += step;
                return {first + (left[index] - first) * part, second + (right[index] - second) * part};
            }

            void Play(float* out, int frames, int channels, int rate, double now) {
                wanted = now - source.updated < kStale ? 1.0f : 0.0f;
                const double step = static_cast<double>(kRate) / rate;
                const float follow = 1.0f - std::exp(-1.0f / (kRemoteFade * static_cast<float>(rate)));
                for (int frame = 0; frame < frames; ++frame, out += channels) {
                    const std::array<float, 2> sides = Next(step);
                    ear.left += (source.ear.left - ear.left) * follow;
                    ear.right += (source.ear.right - ear.right) * follow;
                    const float leftSide = sides[0] * ear.left;
                    const float rightSide = sides[1] * ear.right;
                    if (channels == 1) {
                        out[0] = std::clamp(out[0] + (leftSide + rightSide) * 0.5f, -1.0f, 1.0f);
                        continue;
                    }
                    out[0] = std::clamp(out[0] + leftSide, -1.0f, 1.0f);
                    out[1] = std::clamp(out[1] + rightSide, -1.0f, 1.0f);
                }
            }
        };
        std::map<std::uint32_t, RemoteSpeaker> crowd;

        struct Reader {
            double at = 0.0;
            std::uint64_t seen = 0;
            float fade = 0.0f;
            bool started = false;
        };
        std::array<Reader, kPaths> readers;

        struct Throat {
            float still = 0.0f;
            float level = 1.0f;
            Band band;
            float power = 0.0f;
            float slow = 0.0f;
            float floor = 1e-7f;
            float most = 0.0f;
            float least = 0.0f;
            float echo = 1e-3f;
            float voice = kUsualVoice;
            float silence = 10.0f;
            float engine = -1.0f;
        };
        std::array<Throat, kPaths> throats;

        void RenderPart() {
            speaker.before = {speaker.left.back(), speaker.right.back()};
            speaker.synth->Render(speaker.state, speaker.left.data(), speaker.right.data(), kPart);
            const std::uint64_t start = written.load(std::memory_order_relaxed);
            const float keep = Keep(kRate);
            float sum = 0.0f;
            for (int i = 0; i < kPart; ++i) {
                speaker.level += (speaker.wanted - speaker.level) * 0.002f;
                float& left = speaker.left[static_cast<std::size_t>(i)];
                float& right = speaker.right[static_cast<std::size_t>(i)];
                left *= speaker.level;
                right *= speaker.level;
                const float both = (left + right) * 0.5f;
                const float clear = speaker.band.Pass(both, keep);
                sum += clear * clear;
                ring[(start + static_cast<std::uint64_t>(i)) % kRing].store(both, std::memory_order_relaxed);
            }
            playing.store(std::max(sum / static_cast<float>(kPart), playing.load(std::memory_order_relaxed) * 0.985f), std::memory_order_relaxed);
            written.store(start + kPart, std::memory_order_release);
        }

        std::array<float, 2> Next(double step) {
            while (speaker.place >= kPart) {
                speaker.place -= kPart;
                RenderPart();
            }
            const auto index = static_cast<std::size_t>(speaker.place);
            const auto part = static_cast<float>(speaker.place - static_cast<double>(index));
            const float left = index > 0 ? speaker.left[index - 1] : speaker.before[0];
            const float right = index > 0 ? speaker.right[index - 1] : speaker.before[1];
            speaker.place += step;
            return {left + (speaker.left[index] - left) * part, right + (speaker.right[index] - right) * part};
        }

        float Part(float seconds, float time) { return 1.0f - std::exp(-seconds / time); }

        struct Loudness {
            float all = 0.0f;
            float clear = 0.0f;
        };

        template <typename T>
        Loudness Measure(Band& band, float keep, const T* data, int frames, int channels) {
            constexpr float unit = std::is_same_v<T, std::int16_t> ? 1.0f / 32768.0f : 1.0f;
            Loudness loud;
            for (int frame = 0; frame < frames; ++frame) {
                float together = 0.0f;
                for (int channel = 0; channel < channels; ++channel, ++data) {
                    const float value = static_cast<float>(*data) * unit;
                    loud.all += value * value;
                    together += value;
                }
                const float clear = band.Pass(together / static_cast<float>(channels), keep);
                loud.clear += clear * clear;
            }
            loud.all /= static_cast<float>(frames * channels);
            loud.clear /= static_cast<float>(frames);
            return loud;
        }

        bool Talking(Throat& throat, const Loudness& loud, float seconds) {
            constexpr float kFloorRise = 0.7f;
            constexpr float kEchoRise = 0.25f;
            constexpr float kLeast = 1e-10f;
            const float engine = playing.load(std::memory_order_relaxed);
            throat.power += (loud.clear - throat.power) * Part(seconds, 0.012f);
            throat.slow += (loud.clear - throat.slow) * Part(seconds, 0.05f);
            throat.most = std::max(engine, throat.most * std::exp(-seconds / 0.25f));
            throat.least = std::min(engine, throat.least + (engine - throat.least) * Part(seconds, 0.3f));
            throat.floor = std::clamp(throat.slow, kLeast, std::max(throat.floor * std::exp(seconds * kFloorRise), kLeast));
            if (throat.least > 1e-7f) throat.echo = std::clamp(throat.slow / throat.least, 1e-8f, std::max(throat.echo * std::exp(seconds * kEchoRise), 1e-8f));
            const float limit = std::max(throat.floor * kAboveNoise + throat.echo * throat.most * kAboveEcho, kSofterThanVoice);
            if (throat.power >= limit) {
                throat.silence = 0.0f;
                throat.voice = std::clamp(throat.voice + (loud.all - throat.voice) * Part(seconds, 1.0f), kSoftVoice, kLoudVoice);
            } else {
                throat.silence = std::min(throat.silence + seconds, 10.0f);
            }
            return throat.silence < kPause;
        }

        template <typename T>
        void Hush(Throat& throat, float loud, T* data, int frames, int channels, int rate) {
            const float hold = gateHold.load(std::memory_order_relaxed);
            const bool talking = loud >= gateOpen.load(std::memory_order_relaxed) || (loud >= gateClose.load(std::memory_order_relaxed) && throat.still < hold);
            throat.still = talking ? 0.0f : throat.still + static_cast<float>(frames) / static_cast<float>(rate);
            const bool pass = throat.still < hold;
            if (pass && throat.level >= 1.0f) return;
            const float rise = 1.0f / (kRise * static_cast<float>(rate));
            const float fall = 1.0f / (kFall * static_cast<float>(rate));
            for (int frame = 0; frame < frames; ++frame) {
                throat.level = pass ? std::min(throat.level + rise, 1.0f) : std::max(throat.level - fall, 0.0f);
                for (int channel = 0; channel < channels; ++channel, ++data) *data = static_cast<T>(static_cast<float>(*data) * throat.level);
            }
        }

        double Prepare(Reader& reader, int frames, double step) {
            const std::uint64_t end = written.load(std::memory_order_acquire);
            const bool fresh = end != reader.seen;
            reader.seen = end;
            const double need = static_cast<double>(frames) * step * (1.0 + kCatchUp) + 2.0;
            const double behind = std::max(kBehind, need * 1.5);
            if (behind + need > static_cast<double>(kRing) * 0.8) return 0.0;
            double fill = static_cast<double>(end) - reader.at;
            if (!reader.started || fill < need || fill > behind * 2.0 + need) {
                if (!fresh || static_cast<double>(end) < behind) return 0.0;
                reader.at = static_cast<double>(end) - behind;
                reader.fade = 0.0f;
                reader.started = true;
                fill = behind;
            }
            return step * (1.0 + std::clamp((fill - behind) / behind * 0.02, -kCatchUp, kCatchUp));
        }

        template <typename T>
        void Add(Reader& reader, Throat& throat, float wanted, double pace, T* data, int frames, int channels, int rate) {
            if (throat.engine < 0.0f) throat.engine = wanted;
            const float follow = Part(1.0f / static_cast<float>(rate), wanted < throat.engine ? kDuck : kReturn);
            for (int frame = 0; frame < frames; ++frame) {
                const auto index = static_cast<std::uint64_t>(reader.at);
                const auto part = static_cast<float>(reader.at - static_cast<double>(index));
                const float now = ring[index % kRing].load(std::memory_order_relaxed);
                const float next = ring[(index + 1) % kRing].load(std::memory_order_relaxed);
                reader.at += pace;
                reader.fade = std::min(reader.fade + kFade, 1.0f);
                throat.engine += (wanted - throat.engine) * follow;
                const float value = (now + (next - now) * part) * throat.engine * reader.fade;
                for (int channel = 0; channel < channels; ++channel, ++data) {
                    if constexpr (std::is_same_v<T, std::int16_t>) {
                        *data = static_cast<std::int16_t>(std::clamp(static_cast<float>(*data) + value * 32767.0f, -32768.0f, 32767.0f));
                    } else {
                        *data = std::clamp(*data + value, -1.0f, 1.0f);
                    }
                }
            }
        }

        template <typename T>
        void Blend(int path, T* data, int frames, int channels, int rate) {
            if (!data || frames <= 0 || channels <= 0 || rate <= 0 || path < 0 || path >= kPaths) return;
            Throat& throat = throats[static_cast<std::size_t>(path)];
            Reader& reader = readers[static_cast<std::size_t>(path)];
            const float share = gain.load(std::memory_order_relaxed);
            const bool sending = share > 0.0f;
            double pace = 0.0;
            if (sending) {
                heard.store(true, std::memory_order_relaxed);
                pace = Prepare(reader, frames, static_cast<double>(kRate) / rate);
            } else {
                throat.still = 0.0f;
                throat.level = 1.0f;
                throat.engine = -1.0f;
            }
            const int window = std::max(rate / 100, 1);
            const float keep = Keep(rate);
            while (frames > 0) {
                const int count = std::min(window, frames);
                const Loudness loud = Measure(throat.band, keep, data, count, channels);
                const bool talking = Talking(throat, loud, static_cast<float>(count) / static_cast<float>(rate));
                if (sending) {
                    Hush(throat, loud.all, data, count, channels, rate);
                    const float voice = std::sqrt(throat.voice) / kFullEngine;
                    const float open = std::min(voice * share, kMostEngine);
                    if (pace > 0.0) Add(reader, throat, talking ? std::min(open, voice * kUnderVoice) : open, pace, data, count, channels, rate);
                }
                data += count * channels;
                frames -= count;
            }
        }
    }

    void Set(const EngineSound::State& state, float others, double now) {
        Set(state, others, now, Ear{});
    }

    void Set(const EngineSound::State& state, float others, double now, Ear ear) {
        {
            std::scoped_lock guard(lock);
            if (!current) {
                current = std::make_shared<EngineSound::Synth>(static_cast<std::uint32_t>(now * 1000.0) | 1u);
                quiet.store(false);
                heard.store(false);
            }
            shared = state;
            updated = now;
            localEar = ear;
        }
        gain.store(others, std::memory_order_relaxed);
    }

    Ear From(float right, float distance, float volume) {
        const float fade = std::clamp((kSilent - distance) / (kSilent - kFading), 0.0f, 1.0f);
        const float loud = volume * fade * kNearby / std::max(distance, kNearby);
        const float pan = std::clamp(right, -1.0f, 1.0f) * kMostPan * std::clamp(distance / kNearby, 0.0f, 1.0f);
        return {loud * std::sqrt(1.0f - pan), loud * std::sqrt(1.0f + pan)};
    }

    void Other(std::uint32_t id, const EngineSound::State& state, double now, Ear ear) {
        std::scoped_lock guard(lock);
        RemoteSource& source = others[id];
        if (!source.synth) source.synth = std::make_shared<EngineSound::Synth>(id | 1u);
        source.state = state;
        source.updated = now;
        source.ear = ear;
    }

    void Leave(std::uint32_t id) {
        std::scoped_lock guard(lock);
        others.erase(id);
    }

    void Stop() {
        gain.store(0.0f);
        playing.store(0.0f);
        quiet.store(true);
        std::scoped_lock guard(lock);
        current = nullptr;
        shared = {};
    }

    bool Quiet() { return quiet.load(); }
    bool Sending() { return gain.load(std::memory_order_relaxed) > 0.0f; }
    bool Heard() { return heard.load(std::memory_order_relaxed); }

    void Gate(float open, float close, float hold) {
        gateOpen.store(open, std::memory_order_relaxed);
        gateClose.store(close, std::memory_order_relaxed);
        gateHold.store(hold, std::memory_order_relaxed);
    }

    bool Play(float* out, int frames, int channels, int rate, double now) {
        {
            std::unique_lock guard(lock, std::try_to_lock);
            if (guard.owns_lock()) {
                if (speaker.synth != current) {
                    speaker.synth = current;
                    speaker.left = speaker.right = {};
                    speaker.before = {};
                    speaker.place = kPart;
                    speaker.level = 0.0f;
                }
                speaker.state = shared;
                speaker.updated = updated;
                speaker.ear = localEar;
            }
        }
        if (channels <= 0 || rate <= 0) return false;
        {
            std::unique_lock guard(lock, std::try_to_lock);
            if (guard.owns_lock()) {
                std::erase_if(crowd, [](const auto& entry) { return !others.contains(entry.first); });
                for (const auto& [id, source] : others) crowd[id].Take(source);
            }
        }
        for (auto& [id, other] : crowd) other.Play(out, frames, channels, rate, now);
        if (!speaker.synth) return !crowd.empty();
        speaker.wanted = now - speaker.updated < kStale ? 1.0f : 0.0f;
        const double step = static_cast<double>(kRate) / rate;
        for (int frame = 0; frame < frames; ++frame, out += channels) {
            const std::array<float, 2> sides = Next(step);
            const float leftSide = sides[0] * speaker.ear.left;
            const float rightSide = sides[1] * speaker.ear.right;
            if (channels == 1) {
                out[0] = std::clamp(out[0] + (leftSide + rightSide) * 0.5f, -1.0f, 1.0f);
                continue;
            }
            out[0] = std::clamp(out[0] + leftSide, -1.0f, 1.0f);
            out[1] = std::clamp(out[1] + rightSide, -1.0f, 1.0f);
        }
        quiet.store(speaker.synth->Quiet());
        return true;
    }

    void Send(int path, float* data, int frames, int channels, int rate) { Blend(path, data, frames, channels, rate); }
    void Send(int path, std::int16_t* data, int frames, int channels, int rate) { Blend(path, data, frames, channels, rate); }
}
