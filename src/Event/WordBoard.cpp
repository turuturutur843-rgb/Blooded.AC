#include "WordBoard.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace BloodedVR {
    namespace {
        constexpr float kWide = 1700.0f;
        constexpr float kTall = 330.0f;
        constexpr float kRoom = 1620.0f;
        constexpr float kLetters = 92.0f;
        constexpr float kRowGap = 0.92f;
        constexpr Canvas::Colour kPlate{0.01f, 0.03f, 0.08f, 0.42f};
        constexpr Canvas::Colour kRule{1.0f, 0.8f, 0.4f, 0.75f};
        constexpr Canvas::Colour kSung{1.0f, 0.847f, 0.475f, 1.0f};
        constexpr Canvas::Colour kWaiting{1.0f, 1.0f, 1.0f, 1.0f};
        constexpr Canvas::Colour kGlow{0.15f, 0.45f, 1.0f, 0.3f};
        constexpr Canvas::Colour kNext{0.7f, 0.82f, 1.0f, 0.7f};

        struct Row {
            std::size_t from = 0;
            std::size_t to = 0;
        };

        std::vector<Row> Split(const Canvas::Painter& paint, const std::string& text, float size, float room) {
            const Row whole{0, text.size()};
            if (paint.Width(text, size) <= room) return {whole};
            std::size_t best = std::string::npos;
            float narrowest = 0.0f;
            for (std::size_t at = text.find(' '); at != std::string::npos; at = text.find(' ', at + 1)) {
                const float width = std::max(paint.Width(text.substr(0, at), size), paint.Width(text.substr(at + 1), size));
                if (best != std::string::npos && width >= narrowest) continue;
                best = at;
                narrowest = width;
            }
            if (best == std::string::npos) return {whole};
            return {{0, best}, {best + 1, text.size()}};
        }
    }

    WordBoard::WordBoard(const std::string& words, float width) : lyrics(words), unit(width / kWide) {
        surface.SetLocal({0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1});
        holder.SetActive(false);
    }

    void WordBoard::Draw(Scene::Vector3 place, Scene::Quaternion facing, float time, bool visible, float seconds) {
        constexpr float kFade = 1.2f;
        constexpr float kPop = 2.5f;
        const float wanted = visible && !lyrics.Empty() ? 1.0f : 0.0f;
        alpha += std::clamp(wanted - alpha, -kFade * seconds, kFade * seconds);
        holder.SetActive(alpha > 0.0f);
        if (alpha <= 0.0f) return;
        const Lyrics::Moment moment = lyrics.At(time);
        pop = moment.line == line ? std::max(pop - kPop * seconds, 0.0f) : 1.0f;
        line = moment.line;
        Paint(moment);
        holder.SetWorld(place, facing);
        surface.Draw(mesh);
    }

    void WordBoard::Paint(const Lyrics::Moment& moment) {
        constexpr float kRuleWide = 1500.0f;
        constexpr float kRuleTall = 4.0f;
        constexpr float kMiddle = 40.0f;
        constexpr float kNextMiddle = -112.0f;
        constexpr float kNextTall = 80.0f;
        constexpr float kNextLetters = 50.0f;
        constexpr std::array<std::array<float, 2>, 4> kAround{{{3.0f, 3.0f}, {-3.0f, 3.0f}, {3.0f, -3.0f}, {-3.0f, -3.0f}}};
        mesh.Clear();
        Canvas::Painter paint(mesh, Pack::LoadFont());
        paint.unit = unit;
        paint.alpha = alpha * alpha * (3.0f - 2.0f * alpha);
        paint.Box({-kWide * 0.5f, -kTall * 0.5f, kWide, kTall}, 0.0f, kPlate);
        for (const float side : {-1.0f, 1.0f}) paint.Box({-kRuleWide * 0.5f, side * (kTall * 0.5f - kRuleTall) - kRuleTall * 0.5f, kRuleWide, kRuleTall}, 0.0f, kRule);
        if (!moment.next.empty()) paint.Text({-kRoom * 0.5f, kNextMiddle - kNextTall * 0.5f, kRoom, kNextTall}, moment.next, kNextLetters, kNext);
        if (moment.text.empty()) return;
        const std::vector<Row> rows = Split(paint, moment.text, kLetters, kRoom);
        float widest = 1.0f;
        for (const Row& row : rows) widest = std::max(widest, paint.Width(moment.text.substr(row.from, row.to - row.from), kLetters));
        const float size = kLetters * std::min(kRoom / widest, 1.0f) * (1.0f + 0.06f * pop * pop);
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const std::string text = moment.text.substr(rows[i].from, rows[i].to - rows[i].from);
            const std::size_t cut = std::clamp(moment.sung, rows[i].from, rows[i].to) - rows[i].from;
            const float width = paint.Width(text, size);
            const float done = paint.Width(text.substr(0, cut), size);
            const float bottom = kMiddle + (static_cast<float>(rows.size()) * 0.5f - static_cast<float>(i + 1)) * size * kRowGap;
            const Canvas::Rect area{-width * 0.5f, bottom, width * 1.05f, size};
            for (const auto& [x, y] : kAround) paint.Text({area.x + x, area.y + y, area.w, area.h}, text, size, kGlow, Canvas::Align::Left);
            if (cut > 0) paint.Text(area, text.substr(0, cut), size, kSung, Canvas::Align::Left);
            if (cut < text.size()) paint.Text({area.x + done, area.y, area.w, area.h}, text.substr(cut), size, kWaiting, Canvas::Align::Left);
        }
    }
}
