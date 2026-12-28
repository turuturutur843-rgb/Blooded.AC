#pragma once

#include "Pack.hpp"

#include <array>
#include <string>
#include <vector>

namespace BloodedVR::Canvas {
    using Colour = std::array<float, 4>;

    Colour Solid(const std::array<float, 3>& colour, float alpha = 1.0f);
    Colour Mix(const Colour& from, const Colour& to, float amount);
    Colour Fade(Colour colour, float alpha);
    float Brightness(const Colour& colour);
    Colour Readable(const Colour& behind);

    struct Mesh {
        std::vector<float> positions;
        std::vector<float> uvs;
        std::vector<float> colours;
        std::vector<int> triangles;

        void Clear();
        bool operator==(const Mesh& other) const = default;
    };

    struct Rect {
        float x = 0.0f;
        float y = 0.0f;
        float w = 0.0f;
        float h = 0.0f;

        float Right() const { return x + w; }
        float Bottom() const { return y + h; }
        float MidX() const { return x + w * 0.5f; }
        float MidY() const { return y + h * 0.5f; }
        bool Has(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
        Rect Inset(float amount) const { return {x + amount, y + amount, w - amount * 2.0f, h - amount * 2.0f}; }
    };

    enum class Align { Left, Centre, Right };
    enum class Way { Right, Left, Up, Down };

    enum class Mark { Dots, Chevrons, Swap, Person, Eye, Cube, Skull, Crosshair, Smile, Door, Burger, Globe, Plug, Flask };
    Mark MarkFor(const std::string& category);

    class Painter {
    public:
        Painter(Mesh& mesh, const Pack::Font& font) : mesh(mesh), font(font) {}

        float unit = 1.0f;
        float originX = 0.0f;
        float originY = 0.0f;
        bool down = false;
        float depth = 0.0f;
        float alpha = 1.0f;
        float shiftX = 0.0f;
        float shiftY = 0.0f;
        float zoom = 1.0f;
        float zoomX = 0.0f;
        float zoomY = 0.0f;

        void Box(const Rect& area, float radius, const Colour& colour);
        void Gradient(const Rect& area, float radius, const Colour& top, const Colour& bottom);
        void Glow(const Rect& area, float radius, float spread, const Colour& colour, int layers = 3);
        void Vignette(const Rect& area, float radius, const Colour& centre, const Colour& edge);
        void Frame(const Rect& area, float radius, float thickness, const Colour& colour);
        void Disc(float x, float y, float radius, const Colour& colour);
        void Arc(float x, float y, float inner, float outer, float from, float to, const Colour& colour, float step = 0.2618f);
        void Line(float fromX, float fromY, float toX, float toY, float width, const Colour& colour);
        void Shape(const std::vector<std::array<float, 2>>& points, const Colour& colour);
        void Poly(const std::vector<std::array<float, 2>>& points, const Colour& colour);

        float Width(const std::string& text, float size) const;
        float Text(const Rect& area, const std::string& text, float size, const Colour& colour, Align align = Align::Centre, int lines = 1);

        void Chevron(float x, float y, float size, Way way, const Colour& colour);
        void Star(float x, float y, float radius, bool filled, const Colour& colour);
        void Glass(float x, float y, float size, const Colour& colour);
        void Power(float x, float y, float size, const Colour& colour);
        void Gear(float x, float y, float size, const Colour& colour, const Colour& hole);
        void Tick(float x, float y, float size, const Colour& colour);
        void Cross(float x, float y, float size, const Colour& colour);
        void Crown(float x, float y, float size, const Colour& colour);
        void Wrench(float x, float y, float size, const Colour& colour, float grow = 0.0f);
        void Erase(float x, float y, float size, const Colour& colour, const Colour& mark);

        void RadialGlow(float x, float y, float radius, const Colour& colour, int segments = 18) { RadialGlow(x, y, radius, colour, Rect{}, segments); }
        void RadialGlow(float x, float y, float radius, const Colour& colour, const Rect& clip, int segments = 18);
        void GradientH(const Rect& area, float radius, const Colour& left, const Colour& right);
        void Orbit(float x, float y, float radiusX, float radiusY, float turn, float width, const Colour& colour, float from = 0.0f, float to = 6.2831853f, float step = 0.3f);
        void Sparkle(float x, float y, float radius, const Colour& colour);
        void Drop(float x, float y, float size, const Colour& colour);
        void Symbol(Mark mark, float x, float y, float size, const Colour& colour, const Colour& hole);

    private:
        int Put(float x, float y, float u, float v, const Colour& colour);
        int Put(float x, float y, const Colour& colour) { return Put(x, y, font.white[0], font.white[1], colour); }
        void Strip(const std::vector<std::array<float, 2>>& outer, const std::vector<std::array<float, 2>>& inner, bool closed, const Colour& colour);
        void Glyphs(const std::vector<int>& letters, float x, float baseline, float scale, const Colour& colour);
        float Measure(const std::vector<int>& letters, float scale) const;

        Mesh& mesh;
        const Pack::Font& font;
    };

    std::vector<int> Letters(const std::string& text);
    std::size_t VertexRoom(std::size_t needed);
    std::size_t IndexRoom(std::size_t needed);
}
