#include "Countdown.hpp"

#include "Sound.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR {
    namespace {
        constexpr double kClose = 10.0;
        constexpr Canvas::Colour kPlate{0.01f, 0.03f, 0.08f, 0.62f};
        constexpr Canvas::Colour kTrack{1.0f, 1.0f, 1.0f, 0.14f};
        constexpr Canvas::Colour kCalm{0.45f, 0.72f, 1.0f, 1.0f};
        constexpr Canvas::Colour kHot{1.0f, 0.8f, 0.4f, 1.0f};
        constexpr Canvas::Colour kWords{1.0f, 1.0f, 1.0f, 1.0f};
        constexpr Canvas::Colour kSmall{0.7f, 0.82f, 1.0f, 0.85f};
    }

    struct Countdown::View {
        bool Alive() const { return holder.Alive() && surface.Alive(); }

        Scene::Holder holder{false};
        Scene::Surface surface{holder, Scene::Depth::Front, 2};
        Canvas::Mesh mesh;
    };

    void Countdown::Draw(double left, Scene::Vector3 head, Scene::Vector3 forward, float seconds) {
        constexpr int kTicks = 5;
        constexpr float kPop = 3.0f;
        constexpr float kFollow = 3.0f;
        constexpr float kLevel = 0.2f;
        constexpr float kFar = 2.2f;
        constexpr float kAbove = 0.3f;
        const Scene::Vector3 flat(forward.x, 0.0f, forward.z);
        const bool level = flat.magnitude() > kLevel;
        if (!view || !view->Alive()) {
            view = std::make_shared<View>();
            if (level) ahead = flat;
        }
        if (level) ahead = ahead + (flat * (1.0f / flat.magnitude()) - ahead) * (1.0f - std::exp(-kFollow * seconds));
        const Scene::Vector3 way = ahead * (1.0f / std::max(ahead.magnitude(), 0.01f));
        const int count = std::max(static_cast<int>(std::ceil(left)), 0);
        pop = std::max(pop - kPop * seconds, 0.0f);
        if (count != second) {
            pop = 1.0f;
            if (count < second && count <= kTicks) Sound::Pressed(count == 0 ? Sound::Cue::On : Sound::Cue::Press);
            second = count;
        }
        Paint(*view, left);
        view->holder.SetWorld(head + way * kFar + Scene::Vector3(0.0f, kAbove, 0.0f), Scene::Euler(0.0f, std::atan2(way.x, way.z) * 57.29578f, 0.0f));
        view->surface.Draw(view->mesh);
    }

    void Countdown::Paint(View& target, double left) const {
        constexpr float kMetres = 0.0011f;
        constexpr float kTurn = 6.2831853f;
        constexpr float kRing = 170.0f;
        constexpr float kThick = 20.0f;
        constexpr float kTitleMiddle = 252.0f;
        constexpr float kTitleRoom = 760.0f;
        constexpr float kLetters = 82.0f;
        constexpr float kNumber = 210.0f;
        constexpr float kFadeIn = 0.5f;
        const float near = std::clamp(static_cast<float>(kClose + 0.5 - left), 0.0f, 1.0f);
        const float shown = std::clamp(static_cast<float>(total - left) / kFadeIn, 0.0f, 1.0f) * std::clamp(static_cast<float>((left + kStay) / kStay), 0.0f, 1.0f);
        const Canvas::Colour colour = Canvas::Mix(kCalm, kHot, near);
        const std::string number = second > 0 ? std::to_string(second) : "Now!";
        target.mesh.Clear();
        Canvas::Painter paint(target.mesh, Pack::LoadFont());
        paint.unit = kMetres * (0.7f + 0.3f * near);
        paint.alpha = shown * shown * (3.0f - 2.0f * shown);
        const float letters = std::min(kLetters, kLetters * kTitleRoom / std::max(paint.Width(title, kLetters), 1.0f));
        const float wide = std::max(paint.Width(title, letters) + 90.0f, 420.0f);
        paint.Box({-wide * 0.5f, kTitleMiddle - 74.0f, wide, 148.0f}, 74.0f, kPlate);
        paint.Text({-wide * 0.5f, kTitleMiddle - 26.0f, wide, 90.0f}, title, letters, kWords);
        paint.Text({-wide * 0.5f, kTitleMiddle - 66.0f, wide, 46.0f}, second > 0 ? "starts in" : "is starting", 42.0f, kSmall);
        paint.Disc(0.0f, 0.0f, kRing + 4.0f, kPlate);
        paint.Arc(0.0f, 0.0f, kRing - kThick, kRing, 0.0f, kTurn, kTrack, 0.1f);
        const float rest = std::clamp(static_cast<float>(left / std::max(total, 1.0)), 0.0f, 1.0f);
        if (rest > 0.0f) paint.Arc(0.0f, 0.0f, kRing - kThick, kRing, kTurn * 0.25f, kTurn * (0.25f + rest), colour, 0.1f);
        const float most = (kRing - kThick) * 1.7f;
        const float size = std::min(kNumber, kNumber * most / std::max(paint.Width(number, kNumber), 1.0f)) * (1.0f + 0.16f * near * pop * pop);
        paint.Text({-kRing, -size * 0.5f, kRing * 2.0f, size}, number, size, Canvas::Mix(kWords, colour, 0.5f + 0.5f * pop));
    }
}
