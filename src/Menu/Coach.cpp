#include "Coach.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace BloodedVR::Coach {
    using Canvas::Align;
    using Canvas::Colour;
    using Canvas::Painter;
    using Canvas::Rect;

    namespace {
        constexpr float kEdge = 8.0f;
        constexpr float kFace = 46.0f;
        constexpr float kChoiceHeight = 19.0f;
        constexpr float kChoiceGap = 5.0f;

        void Bot(Painter& paint, const Rect& face, const Palette::Look& look, float voice, double now) {
            constexpr double kBlinkEvery = 3.7;
            constexpr double kBlink = 0.14;
            const Colour ink = look.onAccent;
            const float middle = face.MidX();
            paint.Line(middle, face.y + 2.0f, middle, face.y - 6.0f, 1.8f, look.accent);
            paint.Disc(middle, face.y - 7.0f, 3.2f + voice * 1.2f, look.accent);
            paint.Box(face, 11.0f, look.accent);
            const bool blink = std::fmod(now, kBlinkEvery) < kBlink;
            for (const float side : {-1.0f, 1.0f}) {
                const float x = middle + side * 9.5f;
                const float y = face.y + 17.0f;
                if (blink) paint.Box({x - 5.0f, y - 0.9f, 10.0f, 1.8f}, 0.9f, ink);
                else {
                    paint.Disc(x, y, 5.2f, ink);
                    paint.Disc(x + 1.3f, y - 1.3f, 1.7f, look.accent);
                }
            }
            const float open = 2.4f + 9.0f * std::clamp(voice, 0.0f, 1.0f);
            paint.Box({middle - 9.5f, face.y + 33.0f - open * 0.5f, 19.0f, open}, std::min(open * 0.5f, 4.0f), ink);
        }
    }

    std::vector<Rect> Paint(Painter& paint, const HandMenu::Card& card, const Palette::Look& look, float width, double now, const std::function<float(int)>& pressed) {
        paint.Box({0.0f, 0.0f, width, kHeight}, 14.0f, look.back);
        paint.Frame({0.0f, 0.0f, width, kHeight}, 14.0f, 1.3f, look.accent);
        const Rect face{kEdge + 4.0f, 20.0f, kFace, kFace};
        Bot(paint, face, look, card.voice, now);
        const float left = face.Right() + 11.0f;
        const float right = width - kEdge;
        paint.Text({left, 5.0f, 180.0f, 11.0f}, card.title, 8.4f, look.accent, Align::Left);
        paint.Text({right - 60.0f, 5.0f, 58.0f, 11.0f}, card.count, 7.6f, look.dim, Align::Right);
        paint.Text({left, 17.0f, right - left, 42.0f}, card.text, 11.4f, look.text, Align::Left, 3);

        const std::size_t count = std::min(card.choices.size(), kMostChoices);
        std::vector<Rect> areas;
        float x = right;
        for (std::size_t i = count; i-- > 0;) {
            const HandMenu::Choice& choice = card.choices[i];
            const float wide = std::max(paint.Width(choice.label, 8.8f) + 20.0f, 46.0f);
            x -= wide;
            const Rect area{x, kHeight - kEdge - kChoiceHeight + 1.0f, wide, kChoiceHeight};
            x -= kChoiceGap;
            const float amount = pressed(static_cast<int>(i));
            paint.zoom = 1.0f - 0.06f * amount;
            paint.zoomX = area.MidX();
            paint.zoomY = area.MidY();
            paint.Box(area, 6.0f, choice.strong ? look.accent : Canvas::Mix(look.row, look.accent, amount * 0.55f));
            paint.Text(area.Inset(3.0f), choice.label, 8.8f, choice.strong ? look.onAccent : look.text);
            paint.zoom = 1.0f;
            areas.insert(areas.begin(), area);
        }
        if (card.progress > 0.0f) {
            const Rect track{left, kHeight - kEdge - kChoiceHeight * 0.5f - 0.5f, std::max(x - left - 4.0f, 0.0f), 3.0f};
            paint.Box(track, 1.5f, look.row);
            paint.Box({track.x, track.y, std::max(track.w * std::clamp(card.progress, 0.0f, 1.0f), 3.0f), track.h}, 1.5f, look.accent);
        }
        return areas;
    }
}
