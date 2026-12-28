#include "Labels.hpp"
#include "Core.hpp"
#include "Game.hpp"
#include "Scene.hpp"

#include <android/log.h>

#include <algorithm>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace BloodedVR::Labels {
    using Scene::Quaternion;
    using Scene::Vector3;

    namespace {
        constexpr std::size_t kMost = 48;
        constexpr float kWidth = 14.0f;
        constexpr double kIdle = 15.0;

        struct Wanted {
            std::string text;
            Vector3 position;
            float size = 0.0f;
            std::array<float, 3> colour{};
            bool crown = false;
            bool wrench = false;
            bool drop = false;
        };

        struct Board {
            Scene::Holder holder{false};
            Scene::Surface surface{holder, true};
            Canvas::Mesh mesh;

            Board() { surface.SetLocal({0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1}); }

            bool Alive() const { return holder.Alive() && surface.Alive(); }
        };

        std::vector<Wanted> wanted;
        std::unique_ptr<Board> board;
        double lastUse = 0.0;
        bool broken = false;

        void Show() {
            if (board && !board->Alive()) board.reset();
            if (!board) board = std::make_unique<Board>();
            ::Transform* head = Game::player->Head();
            const Vector3 eyes = head->GetPosition();
            const Quaternion facing = Scene::Look(head->GetForward());
            const Quaternion back(-facing.x, -facing.y, -facing.z, facing.w);
            board->holder.SetWorld(eyes, facing);
            board->mesh.Clear();
            Canvas::Painter paint(board->mesh, Pack::LoadFont());
            std::size_t shown = 0;
            for (const Wanted& label : wanted) {
                if (shown++ >= kMost) break;
                const Vector3 place = Scene::Turn(back, label.position - eyes);
                paint.depth = place.z;
                if (label.crown) {
                    const auto gold = Canvas::Solid(label.colour);
                    paint.RadialGlow(place.x, place.y, label.size * 1.65f, Canvas::Fade(gold, 0.24f), 28);
                    paint.Crown(place.x, place.y - label.size * 0.01f, label.size * 1.38f, Canvas::Solid({0.12f, 0.06f, 0.02f}));
                    paint.Crown(place.x, place.y, label.size * 1.25f, gold);
                    continue;
                }
                if (label.wrench) {
                    const auto colour = Canvas::Solid(label.colour);
                    paint.RadialGlow(place.x, place.y, label.size * 1.55f, Canvas::Fade(colour, 0.24f), 24);
                    paint.Wrench(place.x, place.y, label.size * 1.1f, Canvas::Solid({0.02f, 0.06f, 0.11f}), 0.035f);
                    paint.Wrench(place.x, place.y, label.size * 1.1f, colour);
                    continue;
                }
                if (label.drop) {
                    const auto blood = Canvas::Solid(label.colour);
                    const auto dark = Canvas::Mix(blood, {0.0f, 0.0f, 0.0f, 1.0f}, 0.45f);
                    const float belly = place.y - label.size * 0.14f;
                    paint.RadialGlow(place.x, place.y, label.size * 1.25f, Canvas::Fade(blood, 0.25f), 20);
                    paint.Drop(place.x, place.y, label.size * 1.16f, Canvas::Solid({0.10f, 0.0f, 0.02f}));
                    paint.Drop(place.x, place.y, label.size, blood);
                    paint.Arc(place.x, belly, label.size * 0.19f, label.size * 0.32f, -1.0f, 0.35f, Canvas::Fade(dark, 0.75f));
                    paint.Arc(place.x, belly, label.size * 0.19f, label.size * 0.245f, 2.25f, 3.35f,
                              Canvas::Fade(Canvas::Solid({1.0f, 0.85f, 0.85f}), 0.85f));
                    paint.Disc(place.x - label.size * 0.17f, belly + label.size * 0.16f, label.size * 0.04f,
                               Canvas::Fade(Canvas::Solid({1.0f, 1.0f, 1.0f}), 0.9f));
                    continue;
                }
                std::vector<std::string> lines(1);
                for (const char letter : label.text) {
                    if (letter == '\n') lines.emplace_back();
                    else lines.back() += letter;
                }
                while (lines.size() > 1 && lines.back().empty()) lines.pop_back();
                const float line = label.size / static_cast<float>(lines.size());
                const float width = kWidth * label.size;
                for (std::size_t i = 0; i < lines.size(); ++i) {
                    const float bottom = place.y + label.size * 0.5f - static_cast<float>(i + 1) * line;
                    paint.Text({place.x - width * 0.5f + line * 0.045f, bottom - line * 0.06f, width, line},
                               lines[i], line, Canvas::Solid({0.015f, 0.02f, 0.035f}));
                    paint.Text({place.x - width * 0.5f, bottom, width, line}, lines[i], line,
                               Canvas::Solid(label.colour));
                }
            }
            board->surface.Draw(board->mesh);
        }
    }

    void Draw(std::uintptr_t, const std::string& text, Vector3 position, float size, const std::array<float, 3>& colour) {
        if (!broken && !text.empty()) wanted.push_back({text, position, size, colour});
    }

    void DrawCrown(Vector3 position, float size, const std::array<float, 3>& colour) {
        if (!broken) wanted.push_back({"", position, size, colour, true});
    }

    void DrawWrench(Vector3 position, float size, const std::array<float, 3>& colour) {
        if (!broken) wanted.push_back({"", position, size, colour, false, true});
    }

    void DrawDrop(Vector3 position, float size, const std::array<float, 3>& colour) {
        if (!broken) wanted.push_back({"", position, size, colour, false, false, true});
    }

    void Tick() {
        const double now = Runtime::Now();
        if (!wanted.empty()) lastUse = now;
        if (wanted.empty() && !board) return;
        try {
            if (now - lastUse > kIdle) board.reset();
            else Show();
        } catch (const std::exception& error) {
            board.reset();
            broken = true;
            __android_log_print(ANDROID_LOG_WARN, "Blooded.AC", "names and crowns stopped: %s", error.what());
            Runtime::Notify("Names can't be shown", error.what());
        }
        wanted.clear();
    }
}
