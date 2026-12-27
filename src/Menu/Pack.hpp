#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace BloodedVR::Pack {
    struct Image {
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> pixels;
    };

    struct Glyph {
        float advance = 0.0f;
        std::array<float, 4> box{};
        std::array<float, 4> uv{};
    };

    struct Font {
        float size = 0.0f;
        float ascent = 0.0f;
        float descent = 0.0f;
        float line = 0.0f;
        std::array<float, 2> white{};
        std::unordered_map<int, Glyph> glyphs;
        Image atlas;
    };

    struct Clip {
        std::string name;
        std::vector<std::int16_t> samples;
    };

    struct EmoteEntry {
        std::string name;
        int motion = 0;
    };

    struct EmotePage {
        std::string title;
        std::vector<EmoteEntry> emotes;
    };

    struct Motion {
        static constexpr int kValues = 25;
        static constexpr float kPositionScale = 8000.0f;
        int frames = 0;
        bool loop = true;
        float rate = 30.0f;
        std::vector<std::int16_t> samples;
    };

    struct EmoteBook {
        std::vector<EmotePage> pages;
        std::vector<Motion> motions;
    };

    constexpr int kClipRate = 24000;

    const Font& LoadFont();
    std::vector<Clip> LoadClips(const std::string& entry = "sounds");
    EmoteBook LoadEmotes();
    float ToLinear(float value);
    float ToGamma(float value);
}
