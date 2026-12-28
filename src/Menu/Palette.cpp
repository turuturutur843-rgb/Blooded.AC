#include "Palette.hpp"
#include "Core.hpp"
#include "Data.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Palette {
    namespace {
        Look Build(Canvas::Colour accent, Canvas::Colour back, Canvas::Colour panel, Canvas::Colour text) {
            Look look;
            look.back = back;
            look.panel = panel;
            look.row = Canvas::Mix(panel, text, 0.07f);
            look.accent = accent;
            look.onAccent = Canvas::Readable(accent);
            look.text = text;
            look.dim = Canvas::Mix(text, back, 0.42f);
            return look;
        }

        Canvas::Colour Hue(float hue) {
            const auto channel = [hue](float shift) {
                const float k = std::fmod(shift + hue * 6.0f, 6.0f);
                return 0.95f - 0.6f * std::clamp(std::min(k, 4.0f - k), 0.0f, 1.0f);
            };
            return {channel(5.0f), channel(3.0f), channel(1.0f), 1.0f};
        }
    }

    Look Of(int theme) {
        const Data::Theme& source = Data::themes[static_cast<std::size_t>(std::clamp(theme, 0, static_cast<int>(Data::themes.size()) - 1))];
        return Build({source.main[0], source.main[1], source.main[2], 1.0f}, {source.secondary[0], source.secondary[1], source.secondary[2], 1.0f},
                     {source.panel[0], source.panel[1], source.panel[2], 1.0f}, {source.text[0], source.text[1], source.text[2], 1.0f});
    }

    Look Current() {
        Look look = Of(Options::theme.Int());
        if (Options::customColours.On()) {
            const Canvas::Colour accent{Options::mainRed.Float(), Options::mainGreen.Float(), Options::mainBlue.Float(), 1.0f};
            const Canvas::Colour back{Options::secondRed.Float(), Options::secondGreen.Float(), Options::secondBlue.Float(), 1.0f};
            const Canvas::Colour text = Canvas::Readable(back);
            look = Build(accent, back, Canvas::Mix(back, text, 0.1f), text);
        }
        if (Options::rainbow.On()) {
            look.accent = Hue(static_cast<float>(std::fmod(Runtime::Now() * Options::rainbowSpeed.Float(), 1.0)));
            look.onAccent = Canvas::Readable(look.accent);
        }
        return look;
    }

    int Find(const std::string& name) {
        for (std::size_t i = 0; i < Data::themes.size(); ++i) {
            if (name == Data::themes[i].name) return static_cast<int>(i);
        }
        return -1;
    }
}
