#include "Clay.hpp"

#include <algorithm>
#include <numeric>

namespace BloodedVR::Shape {
    namespace {
        Colour Lit(const Finish& finish, const Vec& normal) {
            static const Vec key = Unit({-0.4f, 0.85f, -0.6f});
            static const Vec fill = Unit({0.7f, -0.15f, -0.6f});
            static const Vec half = Unit(key + Unit({0.0f, 0.4f, -0.9f}));
            const float light = 0.34f + 0.85f * std::max(Dot(normal, key), 0.0f) + 0.22f * std::max(Dot(normal, fill), 0.0f);
            const float shine = finish.gloss * std::pow(std::max(Dot(normal, half), 0.0f), finish.sharp);
            Colour colour = finish.base;
            for (int i = 0; i < 3; ++i) colour[i] = std::clamp(colour[i] * light + shine, 0.0f, 1.0f);
            return colour;
        }

        Colour Sunlit(const Finish& finish, const Vec& normal) {
            static const Vec left = Unit({-0.55f, 0.35f, 0.7f});
            static const Vec right = Unit({0.65f, 0.25f, -0.6f});
            const float sky = std::max(normal.y, 0.0f);
            const float light = 0.44f + 0.42f * sky + 0.26f * std::max(Dot(normal, left), 0.0f) + 0.2f * std::max(Dot(normal, right), 0.0f) - 0.14f * std::max(-normal.y, 0.0f);
            const float edge = std::max(1.0f - std::fabs(normal.y - 0.62f) * 3.2f, 0.0f);
            const float shine = finish.gloss * (0.24f * std::pow(sky, 6.0f) + 0.2f * edge * edge);
            Colour colour = finish.base;
            for (int i = 0; i < 3; ++i) colour[i] = std::clamp(colour[i] * light + shine, 0.0f, 1.0f);
            return colour;
        }

        Vec Turned(const Vec& a, const Vec& b, float degrees) {
            const float turn = degrees / 180.0f * kPi;
            return a * std::cos(turn) + b * std::sin(turn);
        }
    }

    Frame Frame::Pitch(float degrees) const { return {origin, x, Turned(y, z, degrees), Turned(z, y, -degrees)}; }
    Frame Frame::Yaw(float degrees) const { return {origin, Turned(x, z, -degrees), y, Turned(z, x, degrees)}; }
    Frame Frame::Roll(float degrees) const { return {origin, Turned(x, y, degrees), Turned(y, x, -degrees), z}; }

    std::vector<Vec> Curve(const std::vector<Vec>& through, int steps) {
        const int last = static_cast<int>(through.size()) - 1;
        const auto at = [&](int i) { return through[static_cast<std::size_t>(std::clamp(i, 0, last))]; };
        std::vector<Vec> path;
        for (int i = 0; i < last; ++i) {
            const Vec a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
            for (int k = 0; k < steps; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(steps);
                path.push_back((b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * (t * t) + (b * 3.0f - a - c * 3.0f + d) * (t * t * t)) * 0.5f);
            }
        }
        path.push_back(through.back());
        return path;
    }

    int Clay::Put(const Vec& at, const Vec& normal, const Finish& finish) {
        points.push_back(frame.At(at));
        shades.push_back(outside ? Sunlit(finish, frame.Way(normal)) : Lit(finish, frame.Way(normal)));
        if (change) change(points.back(), shades.back());
        return static_cast<int>(points.size()) - 1;
    }

    void Clay::Quad(int a, int b, int c, int d) {
        faces.push_back({a, b, c});
        faces.push_back({a, c, d});
    }

    void Clay::Flat(const Vec& a, const Vec& b, const Vec& c, const Vec& d, const Finish& finish) {
        Vec normal = Unit(Cross(b - a, c - a));
        if (normal.z > 0.0f) normal = normal * -1.0f;
        Quad(Put(a, normal, finish), Put(b, normal, finish), Put(c, normal, finish), Put(d, normal, finish));
    }

    void Clay::Wall(const Vec& a, const Vec& b, const Vec& c, const Vec& d, const Vec& out, const Finish& finish) {
        const Vec normal = Unit(out);
        Quad(Put(a, normal, finish), Put(b, normal, finish), Put(c, normal, finish), Put(d, normal, finish));
    }

    void Clay::Torus(const Vec& centre, float radius, float tube, float from, float to, int around, int sides, const Finish& finish) {
        const int first = static_cast<int>(points.size());
        for (int i = 0; i <= around; ++i) {
            const float turn = from + (to - from) * static_cast<float>(i) / static_cast<float>(around);
            const Vec out{std::cos(turn), std::sin(turn), 0.0f};
            for (int k = 0; k < sides; ++k) {
                const float angle = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(sides);
                const Vec normal = out * std::cos(angle) + Vec{0.0f, 0.0f, 1.0f} * std::sin(angle);
                Put(centre + out * radius + normal * tube, normal, finish);
            }
        }
        for (int i = 0; i < around; ++i) {
            for (int k = 0; k < sides; ++k) {
                const int next = (k + 1) % sides;
                Quad(first + i * sides + k, first + (i + 1) * sides + k, first + (i + 1) * sides + next, first + i * sides + next);
            }
        }
    }

    void Clay::Spin(const Vec& centre, const std::vector<std::array<float, 2>>& profile, int around, const Finish& finish) {
        const int first = static_cast<int>(points.size());
        const int rows = static_cast<int>(profile.size());
        for (int row = 0; row < rows; ++row) {
            const auto& before = profile[static_cast<std::size_t>(std::max(row - 1, 0))];
            const auto& after = profile[static_cast<std::size_t>(std::min(row + 1, rows - 1))];
            const float along = after[0] - before[0];
            const float deep = after[1] - before[1];
            for (int i = 0; i < around; ++i) {
                const float turn = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(around);
                const Vec out{std::cos(turn), std::sin(turn), 0.0f};
                const Vec at = centre + out * profile[static_cast<std::size_t>(row)][0] + Vec{0.0f, 0.0f, profile[static_cast<std::size_t>(row)][1]};
                Put(at, Unit(out * deep + Vec{0.0f, 0.0f, -along}), finish);
            }
        }
        for (int row = 0; row + 1 < rows; ++row) {
            for (int i = 0; i < around; ++i) {
                const int next = (i + 1) % around;
                Quad(first + row * around + i, first + (row + 1) * around + i, first + (row + 1) * around + next, first + row * around + next);
            }
        }
    }

    void Clay::Rod(const Vec& from, const Vec& to, float thick, float thin, int sides, const Finish& finish) {
        const Vec way = Unit(to - from);
        const Vec side = Unit(Cross(way, std::fabs(way.y) > 0.9f ? Vec{1.0f, 0.0f, 0.0f} : Vec{0.0f, 1.0f, 0.0f}));
        const Vec up = Cross(side, way);
        const int first = static_cast<int>(points.size());
        for (const bool end : {false, true}) {
            for (int k = 0; k < sides; ++k) {
                const float angle = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(sides);
                const Vec normal = side * std::cos(angle) + up * std::sin(angle);
                Put((end ? to : from) + normal * (end ? thin : thick), normal, finish);
            }
        }
        for (int k = 0; k < sides; ++k) Quad(first + k, first + sides + k, first + sides + (k + 1) % sides, first + (k + 1) % sides);
    }

    void Clay::Block(const Vec& centre, const Vec& half, float round, const Finish& finish) {
        round = std::min({round, half.x, half.y, half.z});
        const Vec inner{half.x - round, half.y - round, half.z - round};
        const std::vector<float> bends = round > 0.012f ? std::vector<float>{1.0f, 0.4142f, 0.0f} : std::vector<float>{1.0f, 0.0f};
        const auto along = [&](float core) {
            std::vector<float> steps;
            for (const float bend : bends) steps.push_back(-core - bend * round);
            for (std::size_t i = bends.size(); i-- > 0;) steps.push_back(core + bends[i] * round);
            return steps;
        };
        const auto side = [&](const Vec& u, const Vec& v, const Vec& w, float coreU, float coreV, float coreW) {
            const std::vector<float> across = along(coreU);
            const std::vector<float> up = along(coreV);
            const int first = static_cast<int>(points.size());
            for (const float b : up) {
                for (const float a : across) {
                    const float inA = std::clamp(a, -coreU, coreU);
                    const float inB = std::clamp(b, -coreV, coreV);
                    const Vec normal = Unit(u * (a - inA) + v * (b - inB) + w * std::max(round, 1.0e-4f));
                    Put(centre + u * inA + v * inB + w * coreW + normal * round, normal, finish);
                }
            }
            const int wide = static_cast<int>(across.size());
            for (int row = 0; row + 1 < static_cast<int>(up.size()); ++row) {
                for (int i = 0; i + 1 < wide; ++i) Quad(first + row * wide + i, first + row * wide + i + 1, first + (row + 1) * wide + i + 1, first + (row + 1) * wide + i);
            }
        };
        const Vec x{1.0f, 0.0f, 0.0f}, y{0.0f, 1.0f, 0.0f}, z{0.0f, 0.0f, 1.0f};
        for (const float way : {-1.0f, 1.0f}) {
            side(y, z, x * way, inner.y, inner.z, inner.x);
            side(x, z, y * way, inner.x, inner.z, inner.y);
            side(x, y, z * way, inner.x, inner.y, inner.z);
        }
    }

    void Clay::Loft(const std::vector<Row>& rows, const Finish& finish) {
        const int first = static_cast<int>(points.size());
        const int deep = static_cast<int>(rows.size());
        const int wide = static_cast<int>(rows.front().size());
        const auto at = [&](int row, int i) { return rows[static_cast<std::size_t>(std::clamp(row, 0, deep - 1))][static_cast<std::size_t>(std::clamp(i, 0, wide - 1))]; };
        for (int row = 0; row < deep; ++row) {
            for (int i = 0; i < wide; ++i) {
                Vec normal = Unit(Cross(at(row + 1, i) - at(row - 1, i), at(row, i + 1) - at(row, i - 1)));
                const Vec way = frame.Way(normal);
                const Vec place = frame.At(at(row, i));
                if (outside ? Dot(way, place - heart) < 0.0f : Dot(way, place) > 0.0f) normal = normal * -1.0f;
                Put(at(row, i), normal, finish);
            }
        }
        for (int row = 0; row + 1 < deep; ++row) {
            for (int i = 0; i + 1 < wide; ++i) Quad(first + row * wide + i, first + row * wide + i + 1, first + (row + 1) * wide + i + 1, first + (row + 1) * wide + i);
        }
    }

    void Clay::Tube(const Row& path, float radius, int sides, const Finish& finish) {
        const int first = static_cast<int>(points.size());
        const int count = static_cast<int>(path.size());
        Vec side;
        for (int i = 0; i < count; ++i) {
            const Vec way = Unit(path[static_cast<std::size_t>(std::min(i + 1, count - 1))] - path[static_cast<std::size_t>(std::max(i - 1, 0))]);
            const Vec guide = i == 0 ? (std::fabs(way.y) > 0.9f ? Vec{1.0f, 0.0f, 0.0f} : Vec{0.0f, 1.0f, 0.0f}) : side;
            side = Unit(guide - way * Dot(guide, way));
            const Vec up = Cross(way, side);
            for (int k = 0; k < sides; ++k) {
                const float angle = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(sides);
                const Vec normal = side * std::cos(angle) + up * std::sin(angle);
                Put(path[static_cast<std::size_t>(i)] + normal * radius, normal, finish);
            }
        }
        for (int i = 0; i + 1 < count; ++i) {
            for (int k = 0; k < sides; ++k) {
                const int next = (k + 1) % sides;
                Quad(first + i * sides + k, first + (i + 1) * sides + k, first + (i + 1) * sides + next, first + i * sides + next);
            }
        }
    }

    void Clay::Pour(Canvas::Mesh& mesh, bool fromEye) const {
        const Pack::Font& font = Pack::LoadFont();
        const int base = static_cast<int>(mesh.positions.size() / 3);
        for (std::size_t i = 0; i < points.size(); ++i) {
            mesh.positions.insert(mesh.positions.end(), {points[i].x, points[i].y, points[i].z});
            mesh.uvs.insert(mesh.uvs.end(), {font.white[0], font.white[1]});
            mesh.colours.insert(mesh.colours.end(), shades[i].begin(), shades[i].end());
        }
        std::vector<int> order(faces.size());
        std::iota(order.begin(), order.end(), 0);
        std::vector<float> far;
        for (const auto& corners : faces) {
            const Vec sum = points[static_cast<std::size_t>(corners[0])] + points[static_cast<std::size_t>(corners[1])] + points[static_cast<std::size_t>(corners[2])];
            far.push_back(fromEye ? Dot(sum, sum) : points[static_cast<std::size_t>(corners[0])].z + points[static_cast<std::size_t>(corners[1])].z + points[static_cast<std::size_t>(corners[2])].z);
        }
        std::stable_sort(order.begin(), order.end(), [&](int left, int right) { return far[static_cast<std::size_t>(left)] > far[static_cast<std::size_t>(right)]; });
        for (const int face : order) for (const int corner : faces[static_cast<std::size_t>(face)]) mesh.triangles.push_back(base + corner);
    }
}
