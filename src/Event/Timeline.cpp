#include "Timeline.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace BloodedVR {
    namespace {
        constexpr std::uint32_t kVersion = 1;
        constexpr std::size_t kHead = 128;
        constexpr std::size_t kWords = 64;

        struct Reader {
            const std::string& data;
            std::size_t at = 0;

            template <typename T>
            T Take() {
                if (at + sizeof(T) > data.size()) throw std::runtime_error("The event file is cut off");
                T value{};
                std::memcpy(&value, data.data() + at, sizeof(T));
                at += sizeof(T);
                return value;
            }

            std::array<float, 3> Three() { return {Take<float>(), Take<float>(), Take<float>()}; }
        };

        std::size_t Width(Timeline::Kind kind) {
            if (kind == Timeline::kTurn || kind == Timeline::kPlace) return 6;
            return kind == Timeline::kSmallTurn ? 4 : 2;
        }
    }

    Timeline::Timeline(std::string bytes) : data(std::move(bytes)) {
        Reader reader{data};
        if (data.compare(0, 4, "SSHW") != 0) throw std::runtime_error("The event file is damaged");
        reader.at = 4;
        if (reader.Take<std::uint32_t>() != kVersion) throw std::runtime_error("Update the menu to see this event");
        begin = reader.Take<float>();
        end = reader.Take<float>();
        hideFrom = reader.Take<float>();
        hideTo = reader.Take<float>();
        reader.Take<float>();
        gravity = reader.Take<float>();
        nodes = reader.Take<std::int32_t>();
        names = reader.Take<std::uint32_t>();
        tracks.resize(std::min<std::size_t>(reader.Take<std::uint32_t>(), data.size()));
        spans.resize(std::min<std::size_t>(reader.Take<std::uint32_t>(), data.size()));
        buzzes.resize(std::min<std::size_t>(reader.Take<std::uint32_t>(), data.size()));
        const std::size_t start = reader.Take<std::uint32_t>();
        reader.at = kWords;
        wordsFrom = reader.Take<float>();
        wordsTo = reader.Take<float>();
        words = reader.Three();
        wordsWidth = reader.Take<float>();
        reader.at = kHead;
        for (Track& track : tracks) {
            track.node = reader.Take<std::uint16_t>();
            track.kind = static_cast<Kind>(reader.Take<std::uint8_t>());
            track.slot = reader.Take<std::uint8_t>();
            track.first = reader.Take<float>();
            track.rate = reader.Take<float>();
            track.samples = reader.Take<std::int32_t>();
            track.data = start + reader.Take<std::uint32_t>();
            track.low = reader.Three();
            track.span = reader.Three();
            reader.Take<std::uint32_t>();
            const bool fits = track.node < nodes && track.kind < kKinds && track.samples > 0 && track.data + static_cast<std::size_t>(track.samples) * Width(track.kind) <= data.size();
            if (!fits) throw std::runtime_error("The event file is damaged");
        }
        for (Span& span : spans) {
            span.node = static_cast<int>(reader.Take<std::uint32_t>());
            span.from = reader.Take<float>();
            span.to = reader.Take<float>();
            if (span.node >= nodes || span.node < 0) throw std::runtime_error("The event file is damaged");
        }
        for (Buzz& buzz : buzzes) {
            buzz.time = reader.Take<float>();
            buzz.strength = reader.Take<float>();
            buzz.seconds = reader.Take<float>();
        }
    }

    std::uint32_t Timeline::AddName(std::uint32_t names, std::string_view name) {
        constexpr std::uint32_t kPrime = 16777619u;
        for (const char letter : name) names = (names ^ static_cast<unsigned char>(letter)) * kPrime;
        return (names ^ static_cast<unsigned char>('/')) * kPrime;
    }

    std::array<float, 4> Timeline::Turn(const Track& track, int sample) const {
        const std::size_t width = Width(track.kind);
        const int bits = track.kind == kTurn ? 15 : 10;
        const std::uint64_t top = (1u << bits) - 1;
        std::uint64_t packed = 0;
        std::memcpy(&packed, data.data() + track.data + static_cast<std::size_t>(sample) * width, width);
        const std::size_t largest = packed & 3;
        packed >>= 2;
        std::array<float, 4> turn{};
        float sum = 0.0f;
        for (std::size_t i = 0; i < turn.size(); ++i) {
            if (i == largest) continue;
            turn[i] = (static_cast<float>(packed & top) / static_cast<float>(top) - 0.5f) * 1.41421356f;
            sum += turn[i] * turn[i];
            packed >>= bits;
        }
        turn[largest] = std::sqrt(std::max(0.0f, 1.0f - sum));
        return turn;
    }

    float Timeline::Number(const Track& track, int index) const {
        std::uint16_t value = 0;
        std::memcpy(&value, data.data() + track.data + static_cast<std::size_t>(index) * sizeof value, sizeof value);
        return value;
    }

    std::array<float, 4> Timeline::Sample(const Track& track, float time) const {
        const float at = std::clamp((time - track.first) * track.rate, 0.0f, static_cast<float>(track.samples - 1));
        const int from = static_cast<int>(at);
        const int to = std::min(from + 1, track.samples - 1);
        const float part = at - static_cast<float>(from);
        std::array<float, 4> value{};
        if (track.kind == kTurn || track.kind == kSmallTurn) {
            const std::array<float, 4> first = Turn(track, from);
            const std::array<float, 4> second = Turn(track, to);
            float dot = 0.0f;
            for (std::size_t i = 0; i < value.size(); ++i) dot += first[i] * second[i];
            const float sign = dot < 0.0f ? -1.0f : 1.0f;
            float length = 0.0f;
            for (std::size_t i = 0; i < value.size(); ++i) {
                value[i] = first[i] + (second[i] * sign - first[i]) * part;
                length += value[i] * value[i];
            }
            length = std::sqrt(length);
            for (float& axis : value) axis /= length;
            return value;
        }
        const int parts = track.kind == kPlace ? 3 : 1;
        for (int i = 0; i < parts; ++i) {
            const float low = Number(track, from * parts + i);
            const float high = Number(track, to * parts + i);
            value[i] = track.low[i] + track.span[i] * (low + (high - low) * part) / 65535.0f;
        }
        return value;
    }
}
