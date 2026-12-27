#include "RockSkin.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace BloodedVR::Rock {
    namespace {
        constexpr std::size_t kMostPoints = 60000;

        using Point = std::array<float, 3>;
        using Spot = std::array<int, 3>;

        Point Between(const Point& from, const Point& to) { return {to[0] - from[0], to[1] - from[1], to[2] - from[2]}; }

        Point Cross(const Point& a, const Point& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }

        class Field {
        public:
            explicit Field(const Blocks& blocks) : size(blocks.size), values(static_cast<std::size_t>(size.width + 3) * (size.height + 3) * (size.depth + 3)) {
                for (int z = -1; z <= size.depth + 1; ++z) {
                    for (int y = -1; y <= size.height + 1; ++y) {
                        for (int x = -1; x <= size.width + 1; ++x) {
                            int solid = 0;
                            for (int corner = 0; corner < 8; ++corner) solid += blocks.At(x - (corner & 1), y - (corner >> 1 & 1), z - (corner >> 2));
                            values[Index({x, y, z})] = static_cast<float>(4 - solid) / 4.0f;
                        }
                    }
                }
            }

            std::size_t Index(const Spot& spot) const {
                return (static_cast<std::size_t>(spot[2] + 1) * (size.height + 3) + (spot[1] + 1)) * (size.width + 3) + (spot[0] + 1);
            }

            float At(const Spot& spot) const { return values[Index(spot)]; }
            std::size_t Count() const { return values.size(); }

        private:
            Room size;
            std::vector<float> values;
        };
    }

    Skin MakeSkin(const Blocks& blocks) {
        const Room size = blocks.size;
        if (size.width <= 0 || size.height <= 0 || size.depth <= 0) return {};
        const Field field(blocks);
        Skin skin;
        std::vector<int> known(field.Count(), -1);
        for (int z = -1; z <= size.depth; ++z) {
            for (int y = -1; y <= size.height; ++y) {
                for (int x = -1; x <= size.width; ++x) {
                    Point sum{0.0f, 0.0f, 0.0f};
                    int count = 0;
                    for (int edge = 0; edge < 12; ++edge) {
                        const int axis = edge / 4;
                        Spot from{x, y, z};
                        from[(axis + 1) % 3] += edge & 1;
                        from[(axis + 2) % 3] += edge >> 1 & 1;
                        Spot to = from;
                        ++to[axis];
                        const float first = field.At(from);
                        const float second = field.At(to);
                        if ((first < 0.0f) == (second < 0.0f)) continue;
                        for (int i = 0; i < 3; ++i) sum[i] += static_cast<float>(from[i]) + (i == axis ? first / (first - second) : 0.0f);
                        ++count;
                    }
                    if (count == 0) continue;
                    known[field.Index({x, y, z})] = static_cast<int>(skin.points.size());
                    skin.points.push_back({sum[0] / static_cast<float>(count) - 0.5f, sum[1] / static_cast<float>(count) - 0.5f, sum[2] / static_cast<float>(count) - 0.5f});
                }
            }
        }
        if (skin.points.size() > kMostPoints) {
            Blocks box(size);
            std::fill(box.filled.begin(), box.filled.end(), static_cast<std::uint8_t>(1));
            return MakeSkin(box);
        }
        for (int z = 0; z <= size.depth; ++z) {
            for (int y = 0; y <= size.height; ++y) {
                for (int x = 0; x <= size.width; ++x) {
                    for (int axis = 0; axis < 3; ++axis) {
                        const Spot from{x, y, z};
                        Spot to = from;
                        ++to[axis];
                        const bool inside = field.At(from) < 0.0f;
                        if (inside == (field.At(to) < 0.0f)) continue;
                        std::array<int, 4> face{};
                        for (int corner = 0; corner < 4; ++corner) {
                            Spot cell = from;
                            cell[(axis + 1) % 3] -= corner == 0 || corner == 3;
                            cell[(axis + 2) % 3] -= corner < 2;
                            face[corner] = known[field.Index(cell)];
                        }
                        if (!inside) std::swap(face[1], face[3]);
                        skin.faces.push_back(face);
                    }
                }
            }
        }
        std::vector<Point> normals(skin.points.size(), Point{0.0f, 0.0f, 0.0f});
        for (const std::array<int, 4>& face : skin.faces) {
            const Point normal = Cross(Between(skin.points[face[0]], skin.points[face[2]]), Between(skin.points[face[1]], skin.points[face[3]]));
            for (const int corner : face) for (int i = 0; i < 3; ++i) normals[corner][i] += normal[i];
        }
        for (const Point& normal : normals) {
            const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]) + 0.000001f;
            skin.light.push_back(std::max(0.0f, (normal[0] * -0.45f + normal[1] * 0.65f + normal[2] * 0.61f) / length));
        }
        const auto depth = [&](const std::array<int, 4>& face) { return skin.points[face[0]][2] + skin.points[face[1]][2] + skin.points[face[2]][2] + skin.points[face[3]][2]; };
        std::stable_sort(skin.faces.begin(), skin.faces.end(), [&](const auto& first, const auto& second) { return depth(first) < depth(second); });
        return skin;
    }
}
