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
            bool diamond = false;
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
                    paint.Crown(place.x + label.size * 0.045f, place.y - label.size * 0.08f, label.size * 1.08f,
                                Canvas::Solid({0.16f, 0.09f, 0.025f}));
                    paint.Crown(place.x, place.y, label.size, gold);
                    paint.Line(place.x - label.size * 0.42f, place.y - label.size * 0.12f,
                               place.x + label.size * 0.42f, place.y - label.size * 0.12f,
                               label.size * 0.055f, Canvas::Fade(Canvas::Solid({1.0f, 0.98f, 0.72f}), 0.85f));
                    continue;
                }
                if (label.wrench) {
                    const auto colour = Canvas::Solid(label.colour);
                    const auto shadow = Canvas::Solid({0.035f, 0.075f, 0.12f});
                    paint.RadialGlow(place.x, place.y, label.size * 1.55f, Canvas::Fade(colour, 0.24f), 24);
                    paint.Line(place.x - label.size * 0.34f, place.y - label.size * 0.34f,
                               place.x + label.size * 0.13f, place.y + label.size * 0.13f,
                               label.size * 0.22f, shadow);
                    paint.Line(place.x - label.size * 0.34f, place.y - label.size * 0.34f,
                               place.x + label.size * 0.13f, place.y + label.size * 0.13f,
                               label.size * 0.13f, colour);
                    paint.Disc(place.x - label.size * 0.34f, place.y - label.size * 0.34f,
                               label.size * 0.105f, shadow);
                    paint.Disc(place.x - label.size * 0.34f, place.y - label.size * 0.34f,
                               label.size * 0.055f, colour);
                    paint.Arc(place.x + label.size * 0.23f, place.y + label.size * 0.23f,
                              label.size * 0.10f, label.size * 0.20f, 0.35f, 2.65f, shadow, 0.16f);
                    paint.Arc(place.x + label.size * 0.23f, place.y + label.size * 0.23f,
                              label.size * 0.075f, label.size * 0.16f, 0.35f, 2.65f, colour, 0.16f);
                    continue;
                }
                if (label.diamond) {
                    const float half = label.size * 0.5f;
                    const std::vector<std::array<float, 2>> outer = {
                        {place.x, place.y + half}, {place.x + half * 0.72f, place.y},
                        {place.x, place.y - half}, {place.x - half * 0.72f, place.y}
                    };
                    const std::vector<std::array<float, 2>> inner = {
                        {place.x, place.y + half * 0.76f}, {place.x + half * 0.53f, place.y},
                        {place.x, place.y - half * 0.76f}, {place.x - half * 0.53f, place.y}
                    };
                    const auto colour = Canvas::Solid(label.colour);
                    paint.RadialGlow(place.x, place.y, label.size * 1.25f, Canvas::Fade(colour, 0.25f), 20);
                    paint.Shape(outer, Canvas::Solid({0.025f, 0.08f, 0.11f}));
                    paint.Shape(inner, colour);
                    paint.Line(place.x - half * 0.26f, place.y + half * 0.12f,
                               place.x + half * 0.18f, place.y + half * 0.40f,
                               label.size * 0.045f, Canvas::Fade(Canvas::Solid({1.0f, 1.0f, 1.0f}), 0.75f));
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

    void DrawDiamond(Vector3 position, float size, const std::array<float, 3>& colour) {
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
