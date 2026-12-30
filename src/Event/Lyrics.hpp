#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace BloodedVR {
    class Lyrics {
    public:
        struct Moment {
            int line = -1;
            std::string text;
            std::size_t sung = 0;
            std::string next;
        };

        explicit Lyrics(const std::string& text);

        bool Empty() const { return lines.empty(); }
        Moment At(float time) const;

    private:
        struct Word {
            float time = 0.0f;
            std::size_t at = 0;
        };

        struct Line {
            float time = 0.0f;
            std::string text;
            std::vector<Word> words;
        };

        std::size_t Sung(std::size_t index, float time) const;

        std::vector<Line> lines;
    };
}
