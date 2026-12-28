#include "Canvas.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Canvas {
    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr int kCornerSteps = 5;
        constexpr int kEllipsis = 0x2026;
        constexpr float kSmallestText = 0.62f;

        using Points = std::vector<std::array<float, 2>>;

        Points Outline(const Rect& area, float radius) {
            radius = std::clamp(radius, 0.0f, std::min(area.w, area.h) * 0.5f);
            const float centres[4][2] = {{area.Right() - radius, area.y + radius},
                                         {area.x + radius, area.y + radius},
                                         {area.x + radius, area.Bottom() - radius},
                                         {area.Right() - radius, area.Bottom() - radius}};
            Points points;
            for (int corner = 0; corner < 4; ++corner) {
                if (radius <= 0.0f) {
                    points.push_back({centres[corner][0], centres[corner][1]});
                    continue;
                }
                for (int step = 0; step <= kCornerSteps; ++step) {
                    const float angle = (static_cast<float>(corner) + static_cast<float>(step) / kCornerSteps) * kPi * 0.5f;
                    points.push_back({centres[corner][0] + std::cos(angle) * radius, centres[corner][1] - std::sin(angle) * radius});
                }
            }
            return points;
        }

        const Pack::Glyph* Find(const Pack::Font& font, int letter) {
            auto found = font.glyphs.find(letter);
            if (found == font.glyphs.end()) found = font.glyphs.find('?');
            return found == font.glyphs.end() ? nullptr : &found->second;
        }

        std::vector<std::vector<int>> Words(const std::vector<int>& letters) {
            std::vector<std::vector<int>> words(1);
            for (const int letter : letters) {
                if (letter == ' ' || letter == '\n') {
                    if (!words.back().empty()) words.emplace_back();
                } else {
                    words.back().push_back(letter);
                }
            }
            if (words.back().empty()) words.pop_back();
            return words;
        }
    }

    Colour Solid(const std::array<float, 3>& colour, float alpha) { return {colour[0], colour[1], colour[2], alpha}; }

    Colour Mix(const Colour& from, const Colour& to, float amount) {
        Colour mixed;
        for (int i = 0; i < 4; ++i) mixed[i] = from[i] + (to[i] - from[i]) * amount;
        return mixed;
    }

    Colour Fade(Colour colour, float alpha) {
        colour[3] *= alpha;
        return colour;
    }

    float Brightness(const Colour& colour) { return colour[0] * 0.299f + colour[1] * 0.587f + colour[2] * 0.114f; }

    Colour Readable(const Colour& behind) { return Brightness(behind) > 0.58f ? Colour{0.06f, 0.06f, 0.08f, 1.0f} : Colour{0.98f, 0.98f, 1.0f, 1.0f}; }

    void Mesh::Clear() {
        positions.clear();
        uvs.clear();
        colours.clear();
        triangles.clear();
    }

    std::vector<int> Letters(const std::string& text) {
        std::vector<int> letters;
        for (std::size_t i = 0; i < text.size();) {
            const auto lead = static_cast<unsigned char>(text[i]);
            const int extra = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
            int letter = extra == 3 ? lead & 0x07 : extra == 2 ? lead & 0x0F : extra == 1 ? lead & 0x1F : lead;
            ++i;
            for (int k = 0; k < extra && i < text.size(); ++k, ++i) letter = letter << 6 | (static_cast<unsigned char>(text[i]) & 0x3F);
            letters.push_back(letter);
        }
        return letters;
    }

    std::size_t VertexRoom(std::size_t needed) {
        std::size_t room = 256;
        while (room < needed) room *= 2;
        return room;
    }

    std::size_t IndexRoom(std::size_t needed) {
        std::size_t room = 3 * 512;
        while (room < needed) room *= 2;
        return room;
    }

    int Painter::Put(float x, float y, float u, float v, const Colour& colour) {
        x = zoomX + (x - zoomX) * zoom + shiftX;
        y = zoomY + (y - zoomY) * zoom + shiftY;
        mesh.positions.insert(mesh.positions.end(), {(x - originX) * unit, (y - originY) * unit * (down ? -1.0f : 1.0f), depth});
        mesh.uvs.insert(mesh.uvs.end(), {u, v});
        mesh.colours.insert(mesh.colours.end(), {colour[0], colour[1], colour[2], colour[3] * alpha});
        return static_cast<int>(mesh.positions.size() / 3) - 1;
    }

    void Painter::Shape(const Points& points, const Colour& colour) {
        if (points.size() < 3) return;
        float x = 0.0f;
        float y = 0.0f;
        for (const auto& point : points) {
            x += point[0];
            y += point[1];
        }
        const int centre = Put(x / static_cast<float>(points.size()), y / static_cast<float>(points.size()), colour);
        for (const auto& point : points) Put(point[0], point[1], colour);
        const int count = static_cast<int>(points.size());
        for (int i = 0; i < count; ++i) mesh.triangles.insert(mesh.triangles.end(), {centre, centre + 1 + i, centre + 1 + (i + 1) % count});
    }

    void Painter::Strip(const Points& outer, const Points& inner, bool closed, const Colour& colour) {
        const int count = static_cast<int>(std::min(outer.size(), inner.size()));
        if (count < 2) return;
        const int first = static_cast<int>(mesh.positions.size() / 3);
        for (int i = 0; i < count; ++i) {
            Put(outer[i][0], outer[i][1], colour);
            Put(inner[i][0], inner[i][1], colour);
        }
        const int links = closed ? count : count - 1;
        for (int i = 0; i < links; ++i) {
            const int a = first + i * 2;
            const int b = first + (i + 1) % count * 2;
            mesh.triangles.insert(mesh.triangles.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }

    void Painter::Box(const Rect& area, float radius, const Colour& colour) {
        if (area.w <= 0.0f || area.h <= 0.0f) return;
        Shape(Outline(area, radius), colour);
    }

    void Painter::Gradient(const Rect& area, float radius, const Colour& top, const Colour& bottom) {
        Box(area, radius, Mix(top, bottom, 0.5f));
    }

    void Painter::Glow(const Rect& area, float radius, float spread, const Colour& colour, int layers) {
        return;
        if (colour[3] <= 0.001f || spread <= 0.0f || layers < 1) return;
        for (int layer = layers; layer >= 1; --layer) {
            const float t = static_cast<float>(layer) / static_cast<float>(layers);
            const float grow = spread * t;
            const float strength = (1.0f - t * 0.72f) * 1.5f / static_cast<float>(layers);
            Box({area.x - grow, area.y - grow, area.w + grow * 2.0f, area.h + grow * 2.0f}, radius + grow, Fade(colour, strength));
        }
    }

    void Painter::Vignette(const Rect& area, float radius, const Colour& centre, const Colour& edge) {
        if (area.w <= 0.0f || area.h <= 0.0f) return;
        constexpr int kRings = 5;
        const Points outline = Outline(area, radius);
        const int count = static_cast<int>(outline.size());
        const float cx = area.MidX();
        const float cy = area.MidY();
        const int hub = Put(cx, cy, centre);
        for (int ring = 1; ring <= kRings; ++ring) {
            const float s = static_cast<float>(ring) / static_cast<float>(kRings);
            const Colour shade = Mix(centre, edge, std::pow(s, 1.4f));
            for (const auto& point : outline) Put(cx + (point[0] - cx) * s, cy + (point[1] - cy) * s, shade);
        }
        for (int i = 0; i < count; ++i) mesh.triangles.insert(mesh.triangles.end(), {hub, hub + 1 + i, hub + 1 + (i + 1) % count});
        for (int ring = 1; ring < kRings; ++ring) {
            const int inner = hub + 1 + (ring - 1) * count;
            const int outer = hub + 1 + ring * count;
            for (int i = 0; i < count; ++i) {
                const int next = (i + 1) % count;
                mesh.triangles.insert(mesh.triangles.end(), {inner + i, outer + i, outer + next, inner + i, outer + next, inner + next});
            }
        }
    }

    void Painter::Frame(const Rect& area, float radius, float thickness, const Colour& colour) {
        if (area.w <= thickness * 2.0f || area.h <= thickness * 2.0f) return;
        Strip(Outline(area, radius), Outline(area.Inset(thickness), radius > 0.0f ? std::max(radius - thickness, 0.01f) : 0.0f), true, colour);
    }

    void Painter::Disc(float x, float y, float radius, const Colour& colour) { Arc(x, y, 0.0f, radius, 0.0f, kPi * 2.0f, colour); }

    void Painter::Arc(float x, float y, float inner, float outer, float from, float to, const Colour& colour, float step) {
        const float side = down ? -1.0f : 1.0f;
        const bool whole = to - from >= kPi * 2.0f - 0.001f;
        const int steps = std::max(static_cast<int>(std::ceil((to - from) / step)), 2);
        Points far;
        Points near;
        for (int i = 0; i <= steps - (whole ? 1 : 0); ++i) {
            const float angle = from + (to - from) * static_cast<float>(i) / static_cast<float>(steps);
            far.push_back({x + std::cos(angle) * outer, y + std::sin(angle) * outer * side});
            near.push_back({x + std::cos(angle) * inner, y + std::sin(angle) * inner * side});
        }
        if (inner > 0.0f) {
            Strip(far, near, whole, colour);
        } else if (whole) {
            Shape(far, colour);
        } else {
            far.push_back({x, y});
            Shape(far, colour);
        }
    }

    void Painter::Line(float fromX, float fromY, float toX, float toY, float width, const Colour& colour) {
        const float length = std::hypot(toX - fromX, toY - fromY);
        if (length <= 0.0f) return;
        const float sideX = -(toY - fromY) / length * width * 0.5f;
        const float sideY = (toX - fromX) / length * width * 0.5f;
        Shape({{fromX + sideX, fromY + sideY}, {toX + sideX, toY + sideY}, {toX - sideX, toY - sideY}, {fromX - sideX, fromY - sideY}}, colour);
        for (const auto& end : {std::array<float, 2>{fromX, fromY}, std::array<float, 2>{toX, toY}}) {
            Points cap;
            for (int i = 0; i < 8; ++i) cap.push_back({end[0] + std::cos(kPi * 0.25f * i) * width * 0.5f, end[1] + std::sin(kPi * 0.25f * i) * width * 0.5f});
            Shape(cap, colour);
        }
    }

    float Painter::Measure(const std::vector<int>& letters, float scale) const {
        float width = 0.0f;
        for (const int letter : letters) {
            if (const Pack::Glyph* glyph = Find(font, letter)) width += glyph->advance * scale;
        }
        return width;
    }

    float Painter::Width(const std::string& text, float size) const { return Measure(Letters(text), size / font.line); }

    void Painter::Glyphs(const std::vector<int>& letters, float x, float baseline, float scale, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        const float heavy = scale * font.line * 0.045f;
        const Colour ink = Brightness(colour) > 0.35f ? Mix(colour, {1.0f, 1.0f, 1.0f, colour[3]}, 0.25f) : colour;
        for (const int letter : letters) {
            const Pack::Glyph* glyph = Find(font, letter);
            if (!glyph) continue;
            if (glyph->box[2] > glyph->box[0]) {
                for (const float shift : {0.0f, heavy}) {
                    const float left = x + shift + glyph->box[0] * scale;
                    const float right = x + shift + glyph->box[2] * scale;
                    const float top = baseline + glyph->box[1] * scale * side;
                    const float bottom = baseline + glyph->box[3] * scale * side;
                    const int first = Put(left, top, glyph->uv[0], glyph->uv[1], ink);
                    Put(right, top, glyph->uv[2], glyph->uv[1], ink);
                    Put(right, bottom, glyph->uv[2], glyph->uv[3], ink);
                    Put(left, bottom, glyph->uv[0], glyph->uv[3], ink);
                    mesh.triangles.insert(mesh.triangles.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
                }
            }
            x += glyph->advance * scale;
        }
    }

    float Painter::Text(const Rect& area, const std::string& text, float size, const Colour& colour, Align align, int lines) {
        std::vector<int> letters = Letters(text);
        if (letters.empty() || area.w <= 0.0f || size <= 0.0f) return size;
        const float side = down ? -1.0f : 1.0f;
        std::vector<std::vector<int>> rows;
        if (lines <= 1) {
            const float width = Measure(letters, size / font.line);
            if (width > area.w) size *= std::max(area.w / width, kSmallestText);
            rows.push_back(std::move(letters));
        } else {
            const std::vector<std::vector<int>> words = Words(letters);
            const float smallest = size * 0.5f;
            while (true) {
                const float scale = size / font.line;
                const float space = Measure({' '}, scale);
                rows.assign(1, {});
                float used = 0.0f;
                bool fits = true;
                for (const auto& word : words) {
                    const float width = Measure(word, scale);
                    fits = fits && width <= area.w;
                    if (!rows.back().empty() && used + space + width > area.w) {
                        rows.emplace_back();
                        used = 0.0f;
                    }
                    if (!rows.back().empty()) {
                        rows.back().push_back(' ');
                        used += space;
                    }
                    rows.back().insert(rows.back().end(), word.begin(), word.end());
                    used += width;
                }
                fits = fits && static_cast<int>(rows.size()) <= lines && static_cast<float>(rows.size()) * size <= area.h;
                if (fits || size <= smallest) break;
                size *= 0.92f;
            }
            while (static_cast<int>(rows.size()) > lines) {
                std::vector<int> extra = std::move(rows.back());
                rows.pop_back();
                rows.back().push_back(' ');
                rows.back().insert(rows.back().end(), extra.begin(), extra.end());
            }
        }
        const float scale = size / font.line;
        for (auto& row : rows) {
            if (Measure(row, scale) <= area.w) continue;
            const float dots = Measure({kEllipsis}, scale);
            while (!row.empty() && Measure(row, scale) + dots > area.w) row.pop_back();
            row.push_back(kEllipsis);
        }
        const float block = static_cast<float>(rows.size()) * size;
        const float top = area.MidY() + block * 0.5f * side;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const float width = Measure(rows[i], scale);
            const float x = align == Align::Left ? area.x : align == Align::Right ? area.Right() - width : area.MidX() - width * 0.5f;
            const float lineTop = top - static_cast<float>(i) * size * side;
            Glyphs(rows[i], x, lineTop - font.ascent * scale * side, scale, colour);
        }
        return size;
    }

    void Painter::Chevron(float x, float y, float size, Way way, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        const float reach = size * 0.24f;
        const float spread = size * 0.4f;
        const float width = size * 0.17f;
        float tipX = 0.0f;
        float tipY = 0.0f;
        float armX = 0.0f;
        float armY = 0.0f;
        switch (way) {
            case Way::Right: tipX = reach; armY = spread; break;
            case Way::Left: tipX = -reach; armY = spread; break;
            case Way::Up: tipY = reach * side; armX = spread; break;
            case Way::Down: tipY = -reach * side; armX = spread; break;
        }
        Line(x - tipX + armX, y - tipY + armY, x + tipX, y + tipY, width, colour);
        Line(x - tipX - armX, y - tipY - armY, x + tipX, y + tipY, width, colour);
    }

    void Painter::Star(float x, float y, float radius, bool filled, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        const auto outline = [&](float size) {
            Points points;
            for (int i = 0; i < 10; ++i) {
                const float angle = kPi * 0.5f + kPi * 0.2f * static_cast<float>(i);
                const float reach = i % 2 == 0 ? size : size * 0.46f;
                points.push_back({x + std::cos(angle) * reach, y + std::sin(angle) * reach * side});
            }
            return points;
        };
        if (filled) Shape(outline(radius), colour);
        else Strip(outline(radius), outline(radius * 0.66f), true, colour);
    }

    void Painter::Glass(float x, float y, float size, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        const float centreX = x - size * 0.08f;
        const float centreY = y + size * 0.08f * side;
        Arc(centreX, centreY, size * 0.23f, size * 0.34f, 0.0f, kPi * 2.0f, colour);
        Line(centreX + size * 0.24f, centreY - size * 0.24f * side, centreX + size * 0.46f, centreY - size * 0.46f * side, size * 0.13f, colour);
    }

    void Painter::Power(float x, float y, float size, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        Arc(x, y, size * 0.27f, size * 0.39f, kPi * 0.72f, kPi * 2.28f, colour);
        Line(x, y + size * 0.46f * side, x, y + size * 0.06f * side, size * 0.12f, colour);
    }

    void Painter::Gear(float x, float y, float size, const Colour& colour, const Colour& hole) {
        for (int i = 0; i < 8; ++i) {
            const float angle = kPi * 0.25f * static_cast<float>(i);
            const float reach = size * 0.44f;
            Line(x + std::cos(angle) * size * 0.2f, y + std::sin(angle) * size * 0.2f, x + std::cos(angle) * reach, y + std::sin(angle) * reach, size * 0.15f, colour);
        }
        Disc(x, y, size * 0.33f, colour);
        Disc(x, y, size * 0.14f, hole);
    }

    void Painter::Tick(float x, float y, float size, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        const float width = size * 0.15f;
        Line(x - size * 0.32f, y - size * 0.02f * side, x - size * 0.08f, y - size * 0.26f * side, width, colour);
        Line(x - size * 0.08f, y - size * 0.26f * side, x + size * 0.34f, y + size * 0.26f * side, width, colour);
    }

    void Painter::Cross(float x, float y, float size, const Colour& colour) {
        const float reach = size * 0.3f;
        Line(x - reach, y - reach, x + reach, y + reach, size * 0.15f, colour);
        Line(x - reach, y + reach, x + reach, y - reach, size * 0.15f, colour);
    }

    void Painter::Poly(const Points& points, const Colour& colour) {
        const int count = static_cast<int>(points.size());
        if (count < 3) return;
        const int first = static_cast<int>(mesh.positions.size() / 3);
        for (const auto& point : points) Put(point[0], point[1], colour);
        const auto cross = [&](int a, int b, int c) {
            return (points[b][0] - points[a][0]) * (points[c][1] - points[a][1]) - (points[b][1] - points[a][1]) * (points[c][0] - points[a][0]);
        };
        float area = 0.0f;
        for (int i = 0; i < count; ++i) {
            const auto& from = points[i];
            const auto& to = points[(i + 1) % count];
            area += from[0] * to[1] - to[0] * from[1];
        }
        const float turn = area >= 0.0f ? 1.0f : -1.0f;
        std::vector<int> left(count);
        for (int i = 0; i < count; ++i) left[i] = i;
        while (left.size() > 3) {
            bool clipped = false;
            const int size = static_cast<int>(left.size());
            for (int i = 0; i < size && !clipped; ++i) {
                const int a = left[(i + size - 1) % size];
                const int b = left[i];
                const int c = left[(i + 1) % size];
                if (cross(a, b, c) * turn <= 0.0f) continue;
                bool empty = true;
                for (const int other : left) {
                    if (other == a || other == b || other == c) continue;
                    if (cross(a, b, other) * turn >= 0.0f && cross(b, c, other) * turn >= 0.0f && cross(c, a, other) * turn >= 0.0f) {
                        empty = false;
                        break;
                    }
                }
                if (!empty) continue;
                mesh.triangles.insert(mesh.triangles.end(), {first + a, first + b, first + c});
                left.erase(left.begin() + i);
                clipped = true;
            }
            if (!clipped) break;
        }
        if (left.size() == 3) mesh.triangles.insert(mesh.triangles.end(), {first + left[0], first + left[1], first + left[2]});
    }

    void Painter::Crown(float x, float y, float size, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        // drawn from a 1000 wide sketch: five spikes with round tips and a separate band underneath
        const auto at = [&](float px, float py) { return std::array<float, 2>{x + (px - 500.0f) / 800.0f * size, y + (485.0f - py) / 800.0f * size * side}; };
        Poly({at(235, 650), at(157, 437), at(245, 497), at(262, 505), at(278, 497), at(283, 485), at(285, 325),
              at(395, 460), at(412, 470), at(430, 466), at(500, 275), at(570, 466), at(588, 470), at(605, 460),
              at(715, 325), at(717, 485), at(722, 497), at(738, 505), at(755, 497), at(843, 437), at(765, 650),
              at(500, 632)}, colour);
        for (const auto& ball : {at(145, 411), at(277, 297), at(500, 248), at(722, 297), at(855, 411)}) Disc(ball[0], ball[1], size * 0.03f, colour);
        Poly({at(240, 676), at(300, 668), at(500, 660), at(700, 668), at(760, 676), at(762, 705), at(752, 718),
              at(700, 728), at(500, 738), at(300, 728), at(248, 718), at(240, 705)}, colour);
    }

    void Painter::Wrench(float x, float y, float size, const Colour& colour, float grow) {
        const float side = down ? -1.0f : 1.0f;
        constexpr float kLean = 0.70710678f;
        const bool lit = grow <= 0.0f;
        const float pad = grow;
        // along runs from the box end up to the open jaw (up and to the right), across is sideways
        const auto at = [&](float along, float across) {
            const float rightward = (along - across) * kLean;
            const float upward = (along + across) * kLean;
            return std::array<float, 2>{x + rightward * size, y + upward * size * side};
        };
        const auto black = [&](const Colour& ink, float amount) { return Mix(ink, {0.0f, 0.0f, 0.0f, ink[3]}, amount); };
        const auto white = [&](const Colour& ink, float amount) { return Mix(ink, {1.0f, 1.0f, 1.0f, ink[3]}, amount); };
        constexpr float kRingAt = -0.39f;
        constexpr float kRingSize = 0.17f;
        constexpr float kHeadAt = 0.33f;
        constexpr float kHeadSize = 0.25f;
        constexpr float kHalf = 0.125f;
        const float slot = std::max(0.095f - pad, 0.02f);
        const float slotFloor = kHeadAt + 0.01f + pad;
        const Colour steel{0.74f, 0.75f, 0.79f, colour[3]};
        // head: a solid disc with a square slot cut in, made from three convex pieces
        const auto solidHead = [&](float reach, float gap, float floorAt, const Colour& ink) {
            const float wall = std::asin(std::min(gap / reach, 0.95f));
            const float cut = std::acos(std::clamp((floorAt - kHeadAt) / reach, -0.95f, 0.95f));
            const auto rim = [&](float angle) { return at(kHeadAt + std::cos(angle) * reach, std::sin(angle) * reach); };
            Points back;
            for (int i = 0; i <= 20; ++i) back.push_back(rim(cut + (kPi * 2.0f - cut * 2.0f) * static_cast<float>(i) / 20.0f));
            Shape(back, ink);
            for (const float way : {1.0f, -1.0f}) {
                Points jaw{at(floorAt, way * gap)};
                for (int i = 0; i <= 8; ++i) {
                    const float angle = wall + (cut - wall) * static_cast<float>(i) / 8.0f;
                    jaw.push_back(at(kHeadAt + std::cos(angle) * reach, way * std::sin(angle) * reach));
                }
                jaw.push_back(at(floorAt, way * std::sin(cut) * reach));
                Shape(jaw, ink);
            }
        };
        const auto ring = at(kRingAt, 0.0f);
        if (!lit) {
            // flat silhouette used as the outline behind the real icon
            Shape({at(kRingAt, -(kHalf + pad)), at(kHeadAt, -(kHalf + pad)), at(kHeadAt, kHalf + pad), at(kRingAt, kHalf + pad)}, colour);
            Disc(ring[0], ring[1], (kRingSize + pad) * size, colour);
            solidHead(kHeadSize + pad, slot, slotFloor, colour);
            return;
        }
        // wide handle with a darker lower edge and a raised panel down the middle
        const Colour edge = black(colour, 0.3f);
        const Colour panel = black(colour, 0.2f);
        Shape({at(kRingAt, -kHalf), at(kHeadAt, -kHalf), at(kHeadAt, kHalf), at(kRingAt, kHalf)}, colour);
        Shape({at(kRingAt, -kHalf), at(kHeadAt, -kHalf), at(kHeadAt, -kHalf * 0.75f), at(kRingAt, -kHalf * 0.75f)}, edge);
        const auto panelFrom = at(-0.2f, 0.0f);
        const auto panelTo = at(0.14f, 0.0f);
        Line(panelFrom[0], panelFrom[1], panelTo[0], panelTo[1], size * 0.105f, black(colour, 0.36f));
        Line(panelFrom[0], panelFrom[1], panelTo[0], panelTo[1], size * 0.08f, panel);
        const auto shineFrom = at(-0.25f, kHalf * 0.8f);
        const auto shineTo = at(0.2f, kHalf * 0.8f);
        Line(shineFrom[0], shineFrom[1], shineTo[0], shineTo[1], size * 0.022f, white(colour, 0.8f));
        // round box end with a hexagon hole
        Disc(ring[0], ring[1], kRingSize * size, colour);
        Arc(ring[0], ring[1], kRingSize * size * 0.72f, kRingSize * size, -2.35f, 0.3f, edge);
        Points outer;
        Points inner;
        for (int i = 0; i < 6; ++i) {
            const float angle = kPi / 6.0f + kPi / 3.0f * static_cast<float>(i);
            outer.push_back({ring[0] + std::cos(angle) * size * 0.092f, ring[1] + std::sin(angle) * size * 0.092f * side});
            inner.push_back({ring[0] + std::cos(angle) * size * 0.064f, ring[1] + std::sin(angle) * size * 0.064f * side});
        }
        Shape(outer, black(steel, 0.55f));
        Shape(inner, white(steel, 0.75f));
        // steel open-end head
        solidHead(kHeadSize, slot, slotFloor, black(steel, 0.4f));
        solidHead(kHeadSize - 0.04f, slot + 0.04f, slotFloor + 0.04f, steel);
        const auto glint = at(kHeadAt, 0.0f);
        Arc(glint[0], glint[1], (kHeadSize - 0.105f) * size, (kHeadSize - 0.08f) * size, kPi * 0.25f + 1.45f, kPi * 0.25f + 2.55f, white(steel, 0.8f), 0.15f);
    }

    void Painter::Erase(float x, float y, float size, const Colour& colour, const Colour& mark) {
        const float half = size * 0.32f;
        Shape({{x - size * 0.5f, y}, {x - size * 0.2f, y - half}, {x + size * 0.48f, y - half}, {x + size * 0.48f, y + half}, {x - size * 0.2f, y + half}}, colour);
        Cross(x + size * 0.12f, y, size * 0.5f, mark);
    }

    Mark MarkFor(const std::string& category) {
        struct Entry {
            const char* name;
            Mark mark;
        };
        static constexpr Entry entries[] = {
                {"Movement", Mark::Chevrons}, {"Teleport", Mark::Swap},   {"Yourself", Mark::Person},  {"Visual", Mark::Eye},
                {"Items", Mark::Cube},        {"Monsters", Mark::Skull},  {"Weapons", Mark::Crosshair}, {"Fun", Mark::Smile},
                {"Room", Mark::Door},         {"Burger Bot", Mark::Burger}, {"Online", Mark::Globe},    {"Plugins", Mark::Plug},
                {"Experimental", Mark::Flask},
        };
        for (const Entry& entry : entries) {
            if (category == entry.name) return entry.mark;
        }
        return Mark::Dots;
    }

    void Painter::RadialGlow(float x, float y, float radius, const Colour& colour, const Rect& clip, int segments) {
        return;
        if (colour[3] <= 0.002f || radius <= 0.0f || segments < 6) return;
        constexpr int kRings = 4;
        const float side = down ? -1.0f : 1.0f;
        const bool clipped = clip.w > 0.0f && clip.h > 0.0f;
        const int centre = Put(x, y, colour);
        for (int ring = 1; ring <= kRings; ++ring) {
            const float reach = radius * static_cast<float>(ring) / static_cast<float>(kRings);
            for (int i = 0; i < segments; ++i) {
                const float angle = kPi * 2.0f * static_cast<float>(i) / static_cast<float>(segments);
                float px = x + std::cos(angle) * reach;
                float py = y + std::sin(angle) * reach * side;
                if (clipped) {
                    px = std::clamp(px, clip.x, clip.Right());
                    py = std::clamp(py, clip.y, clip.Bottom());
                }
                const float distance = std::min(std::hypot(px - x, py - y) / radius, 1.0f);
                const float falloff = std::pow(1.0f - distance, 1.7f);
                Put(px, py, Fade(colour, falloff));
            }
        }
        for (int i = 0; i < segments; ++i) {
            const int next = (i + 1) % segments;
            mesh.triangles.insert(mesh.triangles.end(), {centre, centre + 1 + i, centre + 1 + next});
        }
        for (int ring = 1; ring < kRings; ++ring) {
            const int inner = centre + 1 + (ring - 1) * segments;
            const int outer = centre + 1 + ring * segments;
            for (int i = 0; i < segments; ++i) {
                const int next = (i + 1) % segments;
                mesh.triangles.insert(mesh.triangles.end(), {inner + i, outer + i, outer + next, inner + i, outer + next, inner + next});
            }
        }
    }

    void Painter::GradientH(const Rect& area, float radius, const Colour& left, const Colour& right) {
        if (area.w <= 0.0f || area.h <= 0.0f) return;
        const Points outline = Outline(area, radius);
        const auto shade = [&](float x) { return Mix(left, right, std::clamp((x - area.x) / area.w, 0.0f, 1.0f)); };
        const int centre = Put(area.MidX(), area.MidY(), shade(area.MidX()));
        for (const auto& point : outline) Put(point[0], point[1], shade(point[0]));
        const int count = static_cast<int>(outline.size());
        for (int i = 0; i < count; ++i) mesh.triangles.insert(mesh.triangles.end(), {centre, centre + 1 + i, centre + 1 + (i + 1) % count});
    }

    void Painter::Orbit(float x, float y, float radiusX, float radiusY, float turn, float width, const Colour& colour, float from, float to, float step) {
        const float side = down ? -1.0f : 1.0f;
        const bool whole = to - from >= kPi * 2.0f - 0.001f;
        const int steps = std::max(static_cast<int>(std::ceil((to - from) / step)), 3);
        const float cosine = std::cos(turn);
        const float sine = std::sin(turn);
        Points outer;
        Points inner;
        for (int i = 0; i <= steps - (whole ? 1 : 0); ++i) {
            const float angle = from + (to - from) * static_cast<float>(i) / static_cast<float>(steps);
            for (int edge = 0; edge < 2; ++edge) {
                const float grow = edge == 0 ? width * 0.5f : -width * 0.5f;
                const float px = std::cos(angle) * (radiusX + grow);
                const float py = std::sin(angle) * (radiusY + grow);
                (edge == 0 ? outer : inner).push_back({x + px * cosine - py * sine, y + (px * sine + py * cosine) * side});
            }
        }
        Strip(outer, inner, whole, colour);
    }

    void Painter::Sparkle(float x, float y, float radius, const Colour& colour) {
        const float waist = radius * 0.22f;
        Shape({{x, y - radius}, {x + waist, y - waist}, {x + radius, y}, {x + waist, y + waist}, {x, y + radius}, {x - waist, y + waist}, {x - radius, y}, {x - waist, y - waist}}, colour);
    }

    void Painter::Drop(float x, float y, float size, const Colour& colour) {
        const float side = down ? -1.0f : 1.0f;
        const auto at = [&](float across, float up) { return std::array<float, 2>{x + across * size, y + up * size * side}; };
        Points points{at(0.0f, 0.5f)};
        constexpr int kSteps = 14;
        for (int i = 0; i <= kSteps; ++i) {
            const float angle = kPi / 6.0f - (kPi * 2.0f * 2.0f / 3.0f) * static_cast<float>(i) / kSteps;
            points.push_back(at(std::cos(angle) * 0.32f, -0.14f + std::sin(angle) * 0.32f));
        }
        Shape(points, colour);
    }

    void Painter::Symbol(Mark mark, float x, float y, float size, const Colour& colour, const Colour& hole) {
        const float side = down ? -1.0f : 1.0f;
        const auto at = [&](float across, float up) { return std::array<float, 2>{x + across * size, y + up * size * side}; };
        const auto rect = [&](float left, float top, float right, float bottom) {
            const auto a = at(left, top);
            const auto b = at(right, bottom);
            return Rect{std::min(a[0], b[0]), std::min(a[1], b[1]), std::abs(b[0] - a[0]), std::abs(b[1] - a[1])};
        };
        const auto line = [&](float x0, float y0, float x1, float y1, float width, const Colour& ink) {
            const auto a = at(x0, y0);
            const auto b = at(x1, y1);
            Line(a[0], a[1], b[0], b[1], size * width, ink);
        };
        switch (mark) {
            case Mark::Chevrons:
                Chevron(x, at(0.0f, 0.17f)[1], size * 0.95f, Way::Up, colour);
                Chevron(x, at(0.0f, -0.17f)[1], size * 0.95f, Way::Up, colour);
                break;
            case Mark::Swap:
                line(-0.4f, 0.17f, 0.4f, 0.17f, 0.12f, colour);
                line(0.4f, 0.17f, 0.2f, 0.34f, 0.12f, colour);
                line(0.4f, 0.17f, 0.2f, 0.0f, 0.12f, colour);
                line(0.4f, -0.17f, -0.4f, -0.17f, 0.12f, colour);
                line(-0.4f, -0.17f, -0.2f, 0.0f, 0.12f, colour);
                line(-0.4f, -0.17f, -0.2f, -0.34f, 0.12f, colour);
                break;
            case Mark::Person: {
                const auto head = at(0.0f, 0.2f);
                Disc(head[0], head[1], size * 0.17f, colour);
                Points body;
                for (int i = 0; i <= 8; ++i) {
                    const float angle = kPi * static_cast<float>(i) / 8.0f;
                    body.push_back(at(std::cos(angle) * 0.34f, -0.42f + std::sin(angle) * 0.46f));
                }
                Shape(body, colour);
                break;
            }
            case Mark::Eye: {
                Points almond;
                for (int i = 0; i <= 10; ++i) {
                    const float u = -1.0f + 0.2f * static_cast<float>(i);
                    almond.push_back(at(u * 0.5f, 0.27f * (1.0f - u * u)));
                }
                for (int i = 9; i >= 1; --i) {
                    const float u = -1.0f + 0.2f * static_cast<float>(i);
                    almond.push_back(at(u * 0.5f, -0.27f * (1.0f - u * u)));
                }
                Shape(almond, colour);
                const auto middle = at(0.0f, 0.0f);
                Disc(middle[0], middle[1], size * 0.15f, hole);
                Disc(middle[0], middle[1], size * 0.07f, colour);
                break;
            }
            case Mark::Cube: {
                Points hex;
                for (int i = 0; i < 6; ++i) {
                    const float angle = kPi / 6.0f + kPi / 3.0f * static_cast<float>(i);
                    hex.push_back(at(std::cos(angle) * 0.45f, std::sin(angle) * 0.45f));
                }
                Shape(hex, colour);
                const auto middle = at(0.0f, 0.0f);
                for (const int corner : {1, 3, 5}) Line(middle[0], middle[1], hex[static_cast<std::size_t>(corner)][0], hex[static_cast<std::size_t>(corner)][1], size * 0.07f, hole);
                break;
            }
            case Mark::Skull: {
                const auto head = at(0.0f, 0.1f);
                Disc(head[0], head[1], size * 0.34f, colour);
                Box(rect(-0.2f, -0.05f, 0.2f, -0.42f), size * 0.05f, colour);
                for (const float across : {-0.14f, 0.14f}) {
                    const auto eye = at(across, 0.08f);
                    Disc(eye[0], eye[1], size * 0.09f, hole);
                }
                line(-0.07f, -0.22f, -0.07f, -0.42f, 0.05f, hole);
                line(0.07f, -0.22f, 0.07f, -0.42f, 0.05f, hole);
                break;
            }
            case Mark::Crosshair: {
                const auto middle = at(0.0f, 0.0f);
                Arc(middle[0], middle[1], size * 0.25f, size * 0.35f, 0.0f, kPi * 2.0f, colour);
                line(0.0f, 0.5f, 0.0f, 0.2f, 0.1f, colour);
                line(0.0f, -0.5f, 0.0f, -0.2f, 0.1f, colour);
                line(0.5f, 0.0f, 0.2f, 0.0f, 0.1f, colour);
                line(-0.5f, 0.0f, -0.2f, 0.0f, 0.1f, colour);
                Disc(middle[0], middle[1], size * 0.07f, colour);
                break;
            }
            case Mark::Smile: {
                const auto middle = at(0.0f, 0.0f);
                Disc(middle[0], middle[1], size * 0.46f, colour);
                for (const float across : {-0.16f, 0.16f}) {
                    const auto eye = at(across, 0.14f);
                    Disc(eye[0], eye[1], size * 0.06f, hole);
                }
                Arc(middle[0], at(0.0f, -0.02f)[1], size * 0.18f, size * 0.26f, kPi * 1.18f, kPi * 1.82f, hole);
                break;
            }
            case Mark::Door: {
                Box(rect(-0.3f, 0.46f, 0.3f, -0.46f), size * 0.06f, colour);
                Box(rect(-0.17f, 0.33f, 0.17f, -0.46f), size * 0.03f, hole);
                const auto knob = at(0.09f, -0.06f);
                Disc(knob[0], knob[1], size * 0.05f, colour);
                break;
            }
            case Mark::Burger: {
                const auto top = at(0.0f, 0.0f);
                Arc(top[0], top[1], 0.0f, size * 0.44f, 0.0f, kPi, colour);
                Box(rect(-0.46f, -0.07f, 0.46f, -0.17f), size * 0.05f, colour);
                Box(rect(-0.4f, -0.24f, 0.4f, -0.38f), size * 0.07f, colour);
                break;
            }
            case Mark::Globe: {
                const auto middle = at(0.0f, 0.0f);
                Arc(middle[0], middle[1], size * 0.36f, size * 0.45f, 0.0f, kPi * 2.0f, colour);
                Orbit(middle[0], middle[1], size * 0.17f, size * 0.4f, 0.0f, size * 0.07f, colour);
                line(-0.4f, 0.0f, 0.4f, 0.0f, 0.07f, colour);
                break;
            }
            case Mark::Plug:
                Box(rect(-0.3f, 0.02f, 0.3f, -0.36f), size * 0.1f, colour);
                Box(rect(-0.2f, 0.46f, -0.1f, 0.0f), size * 0.03f, colour);
                Box(rect(0.1f, 0.46f, 0.2f, 0.0f), size * 0.03f, colour);
                Box(rect(-0.05f, -0.34f, 0.05f, -0.5f), size * 0.02f, colour);
                break;
            case Mark::Flask: {
                Shape({at(-0.12f, 0.46f), at(0.12f, 0.46f), at(0.12f, 0.14f), at(0.44f, -0.38f), at(-0.44f, -0.38f), at(-0.12f, 0.14f)}, colour);
                Shape({at(-0.3f, -0.12f), at(0.3f, -0.12f), at(0.34f, -0.2f), at(-0.34f, -0.2f)}, hole);
                const auto one = at(-0.1f, -0.28f);
                const auto two = at(0.12f, -0.3f);
                Disc(one[0], one[1], size * 0.05f, hole);
                Disc(two[0], two[1], size * 0.04f, hole);
                break;
            }
            case Mark::Dots:
                for (const float across : {-0.28f, 0.0f, 0.28f}) {
                    const auto dot = at(across, 0.0f);
                    Disc(dot[0], dot[1], size * 0.08f, colour);
                }
                break;
        }
    }
}
