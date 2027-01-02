#include "RoyaleBoard.hpp"
#include "Core.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Royale {
    using Canvas::Colour;

    namespace {
        constexpr float kAhead = 1.25f;
        constexpr float kPixel = 0.001f;
        constexpr float kPi = 3.1415927f;
        constexpr float kMapHalf = 224.0f;
        constexpr float kCard = 0.25f;
        constexpr Colour kPlate{0.02f, 0.04f, 0.10f, 0.58f};
        constexpr Colour kTrack{1.0f, 1.0f, 1.0f, 0.16f};
        constexpr Colour kBlue{0.36f, 0.68f, 1.0f, 1.0f};
        constexpr Colour kGreen{0.40f, 0.90f, 0.48f, 1.0f};
        constexpr Colour kRed{1.0f, 0.32f, 0.36f, 1.0f};
        constexpr Colour kSoft{0.80f, 0.88f, 1.0f, 0.85f};

        float Ease(float part) {
            part = std::clamp(part, 0.0f, 1.0f);
            return part * part * (3.0f - 2.0f * part);
        }

        float Until(double time, float fade) { return std::clamp(static_cast<float>(time - Runtime::Now()) / fade, 0.0f, 1.0f); }

        void Bar(Canvas::Painter& paint, const Canvas::Rect& area, float part, const Colour& colour, const std::string& number) {
            const float radius = area.h * 0.5f;
            paint.Box(area, radius, kTrack);
            if (part > 0.0f) paint.Box({area.x, area.y, std::max(area.w * std::min(part, 1.0f), area.h), area.h}, radius, colour);
            paint.Text({area.x, area.y, area.w - radius, area.h}, number, area.h * 0.92f, Board::kWhite, Canvas::Align::Right);
        }
    }

    Board::Board(Kit& kit) { kit.Copy(map, "map"); }

    Board::Panel& Board::Get(std::unique_ptr<Panel>& panel, int layer) const {
        if (!panel || !panel->Alive()) panel = std::make_unique<Panel>(layer);
        return *panel;
    }

    void Board::Say(const std::string& title, const std::string& small, const Colour& colour, double seconds) {
        const double now = Runtime::Now();
        words = {title, small, colour, now, now + seconds};
    }

    void Board::Feed(const std::string& line, const Colour& colour) {
        constexpr std::size_t kMost = 4;
        constexpr double kStay = 6.0;
        feed.push_back({line, colour, Runtime::Now() + kStay});
        while (feed.size() > kMost) feed.pop_front();
    }

    void Board::Hurt(Vector3 way) {
        constexpr std::size_t kMost = 6;
        constexpr double kStay = 1.4;
        stings.push_back({Yaw(way), Runtime::Now() + kStay});
        while (stings.size() > kMost) stings.pop_front();
    }

    void Board::PaintBars(Canvas::Painter& paint, const View& view) const {
        const auto number = [](float value) { return std::to_string(static_cast<int>(std::ceil(value))); };
        const float health = view.health / kFull;
        paint.Box({-330.0f, -500.0f, 660.0f, 130.0f}, 34.0f, kPlate);
        Bar(paint, {-306.0f, -424.0f, 300.0f, 34.0f}, view.shield / kFull, kBlue, number(view.shield));
        Bar(paint, {-306.0f, -476.0f, 300.0f, 40.0f}, health, Canvas::Mix(kRed, kGreen, Ease((health - 0.2f) / 0.4f)), number(view.health));
    }

    void Board::PaintGuns(Canvas::Painter& paint, const View& view) const {
        const GunLine& gun = view.guns[static_cast<std::size_t>(view.active)];
        const GunLine& other = view.guns[static_cast<std::size_t>(1 - view.active)];
        if (!gun.name.empty()) {
            paint.Text({14.0f, -422.0f, 190.0f, 40.0f}, gun.name, 33.0f, gun.colour, Canvas::Align::Left);
            if (gun.reload >= 0.0f) {
                paint.Box({14.0f, -466.0f, 180.0f, 18.0f}, 9.0f, kTrack);
                paint.Box({14.0f, -466.0f, 18.0f + 162.0f * std::min(gun.reload, 1.0f), 18.0f}, 9.0f, kGold);
            } else if (!other.name.empty()) paint.Text({14.0f, -474.0f, 190.0f, 34.0f}, other.name, 25.0f, Canvas::Fade(other.colour, 0.6f), Canvas::Align::Left);
            paint.Text({204.0f, -464.0f, 104.0f, 74.0f}, std::to_string(gun.ammo), 74.0f, gun.ammo * 4 <= gun.mag ? kBad : kWhite, Canvas::Align::Right);
            paint.Text({204.0f, -492.0f, 104.0f, 30.0f}, "of " + std::to_string(gun.mag), 24.0f, kSoft, Canvas::Align::Right);
        }
    }

    void Board::PaintTop(Canvas::Painter& paint, const View& view) const {
        constexpr float kSize = 36.0f;
        constexpr float kGap = 46.0f;
        struct Bit {
            std::string text;
            Colour colour;
        };
        std::vector<Bit> bits{{std::to_string(view.left) + (view.left == 1 ? " monkey left" : " monkeys left"), kWhite}};
        if (!view.clock.empty()) bits.push_back({view.clock, view.hot ? kJam : kCalm});
        if (view.kills > 0) bits.push_back({std::to_string(view.kills) + " out", kGold});
        float wide = -kGap;
        for (const Bit& bit : bits) wide += paint.Width(bit.text, kSize) + kGap;
        float x = -wide * 0.5f;
        paint.Box({x - 34.0f, 318.0f, wide + 68.0f, 62.0f}, 31.0f, kPlate);
        for (const Bit& bit : bits) {
            const float room = paint.Width(bit.text, kSize);
            paint.Text({x - 4.0f, 328.0f, room + 8.0f, 42.0f}, bit.text, kSize, bit.colour);
            x += room + kGap;
        }
    }

    void Board::PaintWords(Canvas::Painter& paint, const View& view) {
        constexpr float kRoom = 1050.0f;
        constexpr float kLine = 42.0f;
        const float shown = Ease(static_cast<float>(Runtime::Now() - words.from) / 0.18f) * Ease(Until(words.to, 0.4f));
        if (shown > 0.0f) {
            const auto fit = [&paint](const std::string& text, float size) { return std::min(size, size * kRoom / std::max(paint.Width(text, size), 1.0f)); };
            const float title = fit(words.title, 92.0f);
            const float small = fit(words.small, 46.0f);
            const float wide = std::max(paint.Width(words.title, title), paint.Width(words.small, small)) + 90.0f;
            const float tall = words.small.empty() ? 122.0f : 178.0f;
            paint.alpha = shown;
            paint.Box({-wide * 0.5f, 268.0f - tall, wide, tall}, 40.0f, kPlate);
            paint.Text({-wide * 0.5f, 154.0f, wide, 100.0f}, words.title, title * (1.12f - 0.12f * shown), words.colour);
            if (!words.small.empty()) paint.Text({-wide * 0.5f, 104.0f, wide, 50.0f}, words.small, small, kSoft);
        } else if (!view.hint.empty()) {
            const float wide = paint.Width(view.hint, 36.0f) + 64.0f;
            paint.alpha = 1.0f;
            paint.Box({-wide * 0.5f, -336.0f, wide, 62.0f}, 31.0f, kPlate);
            paint.Text({-wide * 0.5f, -326.0f, wide, 42.0f}, view.hint, 36.0f, kGold);
        }
        while (!feed.empty() && feed.front().to < Runtime::Now()) feed.pop_front();
        float y = 236.0f;
        for (const Line& line : feed) {
            paint.alpha = Until(line.to, 0.6f);
            const float wide = paint.Width(line.text, 27.0f) + 36.0f;
            paint.Box({600.0f - wide, y, wide, 38.0f}, 19.0f, kPlate);
            paint.Text({600.0f - wide, y + 4.0f, wide, 30.0f}, line.text, 27.0f, line.colour);
            y -= kLine;
        }
        paint.alpha = 1.0f;
    }

    void Board::PaintStings(Canvas::Painter& paint) {
        constexpr float kInner = 330.0f;
        constexpr float kHalf = 0.26f;
        while (!stings.empty() && stings.front().to < Runtime::Now()) stings.pop_front();
        for (const Sting& sting : stings) {
            const float middle = kPi * 0.5f - std::remainder(sting.yaw - yaw, 360.0f) / kDegrees;
            paint.alpha = Ease(Until(sting.to, 1.0f));
            paint.Arc(0.0f, 0.0f, kInner, kInner + 26.0f, middle - kHalf, middle + kHalf, kRed, 0.06f);
        }
        paint.alpha = 1.0f;
    }

    void Board::ShowMap(const View& view) {
        constexpr float kOpen = 7.0f;
        constexpr float kScale = 1000.0f * kCard * 0.5f / kMapHalf;
        constexpr float kEdge = 500.0f * kCard;
        opened = std::clamp(opened + (view.map ? kOpen : -kOpen) * view.seconds, 0.0f, 1.0f);
        const float size = Ease(opened);
        map.Show(size > 0.01f);
        if (size <= 0.01f) {
            if (card && card->Alive()) card->holder.SetActive(false);
            return;
        }
        Panel& panel = Get(card, 3);
        const Vector3 place = view.palm + Vector3(0.0f, 0.10f + kCard * 0.5f * size, 0.0f);
        const Quaternion facing = Scene::Look(place - view.head);
        map.Put(place, facing);
        map.Size({kCard * size, kCard * size, kCard * size});
        panel.mesh.Clear();
        Canvas::Painter paint(panel.mesh, Pack::LoadFont());
        paint.unit = kPixel * size;
        paint.Frame({-kEdge - 4.0f, -kEdge - 4.0f, kEdge * 2.0f + 8.0f, kEdge * 2.0f + 8.0f}, 12.0f, 5.0f, kSoft);
        if (view.path) {
            const auto& way = *view.path;
            paint.Line(way[0] * kScale, way[1] * kScale, way[2] * kScale, way[3] * kScale, 2.0f, Canvas::Fade(kWhite, 0.7f));
        }
        for (const Dot& dot : view.dots) {
            const float x = std::clamp(dot.x * kScale, -kEdge, kEdge);
            const float y = std::clamp(dot.z * kScale, -kEdge, kEdge);
            paint.Disc(x, y, 4.6f, {0.0f, 0.0f, 0.0f, 0.8f});
            paint.Disc(x, y, 3.4f, dot.colour);
        }
        if (!view.where.empty()) {
            const float wide = paint.Width(view.where, 19.0f) + 24.0f;
            paint.Box({-wide * 0.5f, -kEdge - 34.0f, wide, 26.0f}, 13.0f, kPlate);
            paint.Text({-wide * 0.5f, -kEdge - 31.0f, wide, 21.0f}, view.where, 19.0f, kWhite);
        }
        panel.holder.SetActive(true);
        panel.holder.SetWorld(place, facing);
        panel.surface.Draw(panel.mesh);
    }

    void Board::Frame(const View& view) {
        constexpr float kFollow = 13.0f;
        constexpr float kSteep = 75.0f;
        constexpr float kSour = 1.6f;
        constexpr float kFog = 3000.0f;
        const Vector3 look = Angles(view.look);
        const float part = placed ? 1.0f - std::exp(-kFollow * view.seconds) : 1.0f;
        yaw = MixTurn(yaw, look.y, part);
        pitch = Mix(pitch, std::clamp(look.x, -kSteep, kSteep), part);
        placed = true;
        const Quaternion facing = Scene::Euler(pitch, yaw, 0.0f);
        const Vector3 place = view.head + Scene::Turn(facing, {0.0f, 0.0f, kAhead});
        Panel& panel = Get(front, 2);
        panel.mesh.Clear();
        Canvas::Painter paint(panel.mesh, Pack::LoadFont());
        paint.unit = kPixel;
        PaintStings(paint);
        if (view.left > 0) PaintTop(paint, view);
        if (view.playing) {
            PaintBars(paint, view);
            PaintGuns(paint, view);
        }
        PaintWords(paint, view);
        panel.holder.SetWorld(place, facing);
        panel.surface.Draw(panel.mesh);
        sour = std::clamp(sour + (view.jelly ? kSour : -kSour) * view.seconds, 0.0f, 1.0f);
        if (sour > 0.0f || shade) {
            Panel& veil = Get(shade, 0);
            veil.mesh.Clear();
            Canvas::Painter wash(veil.mesh, Pack::LoadFont());
            wash.unit = kPixel;
            if (sour > 0.0f) wash.Box({-kFog, -kFog, kFog * 2.0f, kFog * 2.0f}, 1.0f, Canvas::Fade(kJam, 0.20f * Ease(sour)));
            veil.holder.SetWorld(place, facing);
            veil.surface.Draw(veil.mesh);
        }
        ShowMap(view);
    }
}
