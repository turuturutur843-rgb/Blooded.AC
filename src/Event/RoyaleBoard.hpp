#pragma once

#include "Canvas.hpp"
#include "RoyaleKit.hpp"
#include "RoyaleMath.hpp"

#include <array>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::Royale {
    class Board {
    public:
        static constexpr Canvas::Colour kWhite{1.0f, 1.0f, 1.0f, 1.0f};
        static constexpr Canvas::Colour kCalm{0.55f, 0.80f, 1.0f, 1.0f};
        static constexpr Canvas::Colour kGood{0.52f, 0.95f, 0.58f, 1.0f};
        static constexpr Canvas::Colour kGold{1.0f, 0.82f, 0.38f, 1.0f};
        static constexpr Canvas::Colour kBad{1.0f, 0.45f, 0.48f, 1.0f};
        static constexpr Canvas::Colour kJam{1.0f, 0.45f, 0.82f, 1.0f};

        struct GunLine {
            std::string name;
            Canvas::Colour colour = kWhite;
            int ammo = 0;
            int mag = 0;
            float reload = -1.0f;
        };

        struct Dot {
            float x = 0.0f;
            float z = 0.0f;
            Canvas::Colour colour = kWhite;
        };

        struct View {
            Vector3 head{0, 0, 0};
            Quaternion look{0, 0, 0, 1};
            float seconds = 0.0f;
            bool playing = false;
            float health = 0.0f;
            float shield = 0.0f;
            std::array<GunLine, 2> guns;
            int active = 0;
            int left = 0;
            int kills = 0;
            std::string clock;
            bool hot = false;
            bool jelly = false;
            std::string hint;
            Vector3 palm{0, 0, 0};
            bool map = false;
            std::string where;
            std::vector<Dot> dots;
            std::optional<std::array<float, 4>> path;
        };

        explicit Board(Kit& kit);
        Board(const Board&) = delete;
        Board& operator=(const Board&) = delete;

        void Say(const std::string& title, const std::string& small, const Canvas::Colour& colour, double seconds = 2.6);
        void Feed(const std::string& line, const Canvas::Colour& colour);
        void Hurt(Vector3 way);
        void Frame(const View& view);

    private:
        struct Panel {
            explicit Panel(int layer) : surface(holder, Scene::Depth::Front, layer) {}
            bool Alive() const { return holder.Alive() && surface.Alive(); }

            Scene::Holder holder{false};
            Scene::Surface surface;
            Canvas::Mesh mesh;
        };

        struct Words {
            std::string title;
            std::string small;
            Canvas::Colour colour = kWhite;
            double from = 0.0;
            double to = 0.0;
        };

        struct Line {
            std::string text;
            Canvas::Colour colour = kWhite;
            double to = 0.0;
        };

        struct Sting {
            float yaw = 0.0f;
            double to = 0.0;
        };

        Panel& Get(std::unique_ptr<Panel>& panel, int layer) const;
        void PaintBars(Canvas::Painter& paint, const View& view) const;
        void PaintGuns(Canvas::Painter& paint, const View& view) const;
        void PaintTop(Canvas::Painter& paint, const View& view) const;
        void PaintWords(Canvas::Painter& paint, const View& view);
        void PaintStings(Canvas::Painter& paint);
        void ShowMap(const View& view);

        std::unique_ptr<Panel> front;
        std::unique_ptr<Panel> shade;
        std::unique_ptr<Panel> card;
        Piece map;
        Words words;
        std::deque<Line> feed;
        std::deque<Sting> stings;
        float yaw = 0.0f;
        float pitch = 0.0f;
        float sour = 0.0f;
        float opened = 0.0f;
        bool placed = false;
    };
}
