#include "Lyrics.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <sstream>
#include <string_view>

namespace BloodedVR {
    namespace {
        constexpr std::string_view kSpaces = " \t\r\n";

        std::string Trim(const std::string& text) {
            const std::size_t first = text.find_first_not_of(kSpaces);
            return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(kSpaces) - first + 1);
        }

        bool StartsLetter(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }

        std::size_t Count(const std::string& text) { return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), StartsLetter)); }

        std::size_t Offset(const std::string& text, std::size_t letters) {
            std::size_t at = 0;
            for (; at < text.size(); ++at) if (StartsLetter(text[at]) && letters-- == 0) break;
            return at;
        }

        std::optional<float> Tag(const std::string& row, std::size_t& at, char open, char close) {
            if (at >= row.size() || row[at] != open) return std::nullopt;
            const std::size_t end = row.find(close, at);
            const std::size_t colon = row.find(':', at);
            if (end == std::string::npos || colon == std::string::npos || colon > end) return std::nullopt;
            const std::string minutes = row.substr(at + 1, colon - at - 1);
            std::string seconds = row.substr(colon + 1, end - colon - 1);
            std::replace(seconds.begin(), seconds.end(), ':', '.');
            const bool numbers = !minutes.empty() && !seconds.empty() && (minutes + seconds).find_first_not_of("0123456789.") == std::string::npos;
            if (!numbers) return std::nullopt;
            at = end + 1;
            return std::strtof(minutes.c_str(), nullptr) * 60.0f + std::strtof(seconds.c_str(), nullptr);
        }

        std::optional<float> Shift(const std::string& row) {
            constexpr std::string_view kName = "[offset:";
            if (row.size() < kName.size()) return std::nullopt;
            for (std::size_t i = 0; i < kName.size(); ++i) if ((row[i] | 0x20) != (kName[i] | 0x20)) return std::nullopt;
            return std::strtof(row.c_str() + kName.size(), nullptr) / -1000.0f;
        }
    }

    Lyrics::Lyrics(const std::string& text) {
        constexpr std::string_view kMark = "\xEF\xBB\xBF";
        float shift = 0.0f;
        std::istringstream stream(text.starts_with(kMark) ? text.substr(kMark.size()) : text);
        std::string raw;
        while (std::getline(stream, raw)) {
            const std::string row = Trim(raw);
            if (const auto found = Shift(row)) {
                shift = *found;
                continue;
            }
            std::vector<float> times;
            std::size_t at = 0;
            while (const auto time = Tag(row, at, '[', ']')) times.push_back(*time);
            Line line;
            while (at < row.size()) {
                if (const auto time = Tag(row, at, '<', '>')) line.words.push_back({*time, Count(line.text)});
                else if (line.text.empty() && row[at] == ' ') ++at;
                else line.text += row[at++];
            }
            const std::size_t cut = line.text.find_last_not_of(kSpaces);
            line.text.resize(cut == std::string::npos ? 0 : cut + 1);
            for (const float time : times) {
                line.time = time;
                lines.push_back(line);
            }
        }
        for (Line& line : lines) {
            line.time += shift;
            for (Word& word : line.words) word.time += shift;
        }
        std::stable_sort(lines.begin(), lines.end(), [](const Line& left, const Line& right) { return left.time < right.time; });
    }

    std::size_t Lyrics::Sung(std::size_t index, float time) const {
        constexpr float kLastGap = 4.0f;
        constexpr float kLastWord = 0.6f;
        const Line& line = lines[index];
        const auto count = static_cast<float>(Count(line.text));
        float sung = 0.0f;
        if (line.words.empty()) {
            const float gap = index + 1 < lines.size() ? lines[index + 1].time - line.time : kLastGap;
            const float length = std::clamp(std::min(gap * 0.92f, 0.5f + count * 0.085f), 0.4f, 8.0f);
            sung = std::ceil(count * std::clamp((time - line.time) / length, 0.0f, 1.0f));
        }
        for (std::size_t i = 0; i < line.words.size() && time >= line.words[i].time; ++i) {
            const bool last = i + 1 == line.words.size();
            const float from = static_cast<float>(line.words[i].at);
            const float to = last ? count : static_cast<float>(line.words[i + 1].at);
            const float until = last ? line.words[i].time + kLastWord : line.words[i + 1].time;
            sung = std::round(from + (to - from) * std::clamp((time - line.words[i].time) / std::max(0.05f, until - line.words[i].time), 0.0f, 1.0f));
        }
        return static_cast<std::size_t>(std::clamp(sung, 0.0f, count));
    }

    Lyrics::Moment Lyrics::At(float time) const {
        constexpr std::size_t kAhead = 3;
        const auto after = std::upper_bound(lines.begin(), lines.end(), time, [](float now, const Line& line) { return now < line.time; });
        const auto index = static_cast<std::size_t>(after - lines.begin());
        Moment moment;
        moment.line = static_cast<int>(index) - 1;
        if (index > 0) {
            moment.text = lines[index - 1].text;
            moment.sung = Offset(moment.text, Sung(index - 1, time));
        }
        for (std::size_t i = index; i < std::min(index + kAhead, lines.size()) && moment.next.empty(); ++i) moment.next = lines[i].text;
        return moment;
    }
}
