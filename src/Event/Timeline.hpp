#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace BloodedVR {
    class Timeline {
    public:
        static constexpr std::uint32_t kNoNames = 2166136261u;

        enum Kind : std::uint8_t { kTurn, kSmallTurn, kPlace, kSize, kShape, kKinds };

        struct Track {
            int node = 0;
            Kind kind = kTurn;
            int slot = 0;
            float first = 0.0f;
            float rate = 0.0f;
            int samples = 0;
            std::size_t data = 0;
            std::array<float, 3> low{};
            std::array<float, 3> span{};
        };

        struct Span {
            int node = 0;
            float from = 0.0f;
            float to = 0.0f;
        };

        struct Buzz {
            float time = 0.0f;
            float strength = 0.0f;
            float seconds = 0.0f;
        };

        explicit Timeline(std::string bytes);

        static std::uint32_t AddName(std::uint32_t names, std::string_view name);
        std::array<float, 4> Sample(const Track& track, float time) const;

        float begin = 0.0f;
        float end = 0.0f;
        float hideFrom = 0.0f;
        float hideTo = 0.0f;
        float gravity = 1.0f;
        int nodes = 0;
        std::uint32_t names = 0;
        float wordsFrom = 0.0f;
        float wordsTo = 0.0f;
        std::array<float, 3> words{};
        float wordsWidth = 0.0f;
        std::vector<Track> tracks;
        std::vector<Span> spans;
        std::vector<Buzz> buzzes;

    private:
        std::array<float, 4> Turn(const Track& track, int sample) const;
        float Number(const Track& track, int index) const;

        std::string data;
    };
}
