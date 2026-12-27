#include "EmoteWheel.hpp"

#include <cmath>
#include <utility>

namespace BloodedVR {
    using Canvas::Rect;
    using Scene::Quaternion;
    using Scene::Vector3;

    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr float kSize = 0.2f;
        constexpr float kInner = 0.36f;
        constexpr float kGap = 0.012f;
        constexpr float kFine = kPi / 48.0f;

        float SlotAngle(int slot) { return kPi * 0.5f - static_cast<float>(slot) * kPi * 0.25f; }
    }

    EmoteWheel::EmoteWheel(const std::array<float, 3>& colour, std::string nothing)
        : holder(false), surface(std::make_unique<Scene::Surface>(holder)), bright(Canvas::Solid(colour, 0.95f)), nothing(std::move(nothing)) {
        surface->SetLocal({0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1});
        Paint();
    }

    void EmoteWheel::Paint() {
        mesh.Clear();
        Canvas::Painter paint(mesh, Pack::LoadFont());
        paint.unit = kSize;
        const Canvas::Colour dark{0.04f, 0.04f, 0.06f, 0.82f};
        const Canvas::Colour light{1.0f, 1.0f, 1.0f, 1.0f};
        const float half = kPi / static_cast<float>(kSlots);
        for (int i = 0; i < kSlots; ++i) {
            const float angle = SlotAngle(i);
            const bool chosen = i == selected;
            const float outer = chosen ? 1.06f : 1.0f;
            const float trim = kGap / kInner;
            paint.Arc(0.0f, 0.0f, kInner, outer, angle - half + trim, angle + half - trim, chosen ? bright : dark, kFine);
        }
        paint.Arc(0.0f, 0.0f, 0.0f, kInner - 0.03f, 0.0f, kPi * 2.0f, dark, kFine);
        paint.Arc(0.0f, 0.0f, 1.07f, 1.09f, 0.0f, kPi * 2.0f, bright, kFine);
        for (int i = 0; i < kSlots; ++i) {
            const float angle = SlotAngle(i);
            const Rect area{std::cos(angle) * 0.7f - 0.23f, std::sin(angle) * 0.7f - 0.15f, 0.46f, 0.3f};
            paint.Text(area, names[i], 0.12f, i == selected ? Canvas::Readable(bright) : light, Canvas::Align::Centre, 3);
        }
        paint.Text({-1.0f, 1.15f, 2.0f, 0.2f}, title, 0.18f, light);
        paint.Text({-0.25f, -0.2f, 0.5f, 0.4f}, selected < 0 ? nothing : names[selected], 0.14f, light, Canvas::Align::Centre, 3);
        surface->Draw(mesh);
    }

    void EmoteWheel::SetPlace(Vector3 position, Quaternion rotation, float scale) {
        holder.SetScale(scale);
        holder.SetWorld(position, rotation);
    }

    void EmoteWheel::SetPage(const std::string& page, const std::array<std::string, kSlots>& entries) {
        names = entries;
        title = page;
        selected = -1;
        Paint();
    }

    void EmoteWheel::Select(int slot) {
        if (slot == selected) return;
        selected = slot;
        Paint();
    }
}
