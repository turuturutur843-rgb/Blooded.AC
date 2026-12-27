#include "RockShapes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace BloodedVR::Rock {
    namespace {
        constexpr int kThinnest = 2;
        constexpr std::size_t kMostFaces = 2000000;
        constexpr float kPi = 3.14159265f;

        bool FullCube(const Blocks& blocks, int x, int y, int z) {
            for (int corner = 0; corner < 8; ++corner) {
                if (!blocks.At(x + (corner & 1), y + (corner >> 1 & 1), z + (corner >> 2))) return false;
            }
            return true;
        }

        bool InCube(const Blocks& blocks, int x, int y, int z) {
            for (int corner = 0; corner < 8; ++corner) {
                if (FullCube(blocks, x - (corner & 1), y - (corner >> 1 & 1), z - (corner >> 2))) return true;
            }
            return false;
        }

        template <typename Action>
        void Each(const Blocks& blocks, const Action& action) {
            for (int z = 0; z < blocks.size.depth; ++z) {
                for (int y = 0; y < blocks.size.height; ++y) {
                    for (int x = 0; x < blocks.size.width; ++x) action(x, y, z);
                }
            }
        }

        void Thicken(Blocks& blocks, const Blocks& skin) {
            Blocks near(blocks.size);
            Each(blocks, [&](int x, int y, int z) {
                if (!FullCube(blocks, x, y, z)) return;
                for (int k = -1; k <= 2; ++k) for (int j = -1; j <= 2; ++j) for (int i = -1; i <= 2; ++i) near.Fill(x + i, y + j, z + k);
            });
            const Blocks before = blocks;
            Each(before, [&](int x, int y, int z) {
                if (near.At(x, y, z) || (!before.At(x, y, z) && !skin.At(x, y, z)) || InCube(blocks, x, y, z)) return;
                int best = -1;
                int most = -1;
                for (int corner = 0; corner < 8; ++corner) {
                    const int left = x - (corner & 1);
                    const int low = y - (corner >> 1 & 1);
                    const int back = z - (corner >> 2);
                    if (!blocks.Inside(left, low, back) || !blocks.Inside(left + 1, low + 1, back + 1)) continue;
                    int score = 0;
                    for (int part = 0; part < 8; ++part) {
                        const int i = left + (part & 1);
                        const int j = low + (part >> 1 & 1);
                        const int k = back + (part >> 2);
                        score += before.At(i, j, k) * 4 + skin.At(i, j, k) * 2 + near.At(i, j, k);
                    }
                    if (score <= most) continue;
                    most = score;
                    best = corner;
                }
                if (best < 0) return;
                for (int part = 0; part < 8; ++part) blocks.Fill(x - (best & 1) + (part & 1), y - (best >> 1 & 1) + (part >> 1 & 1), z - (best >> 2) + (part >> 2));
            });
        }

        void Bridge(Blocks& blocks, const Blocks& skin) {
            const Room size = blocks.size;
            const int count = static_cast<int>(blocks.filled.size());
            const auto place = [&](int index) { return std::array<int, 3>{index % size.width, index / size.width % size.height, index / size.width / size.height}; };
            const auto around = [&](int index, int reach, const auto& action) {
                const auto [x, y, z] = place(index);
                for (int part = 0; part < 27; ++part) {
                    const std::array<int, 3> step{part % 3 - 1, part / 3 % 3 - 1, part / 9 - 1};
                    const int away = std::abs(step[0]) + std::abs(step[1]) + std::abs(step[2]);
                    if (away == 0 || away > reach || !blocks.Inside(x + step[0], y + step[1], z + step[2])) continue;
                    action(static_cast<int>(blocks.Index(x + step[0], y + step[1], z + step[2])));
                }
            };
            Blocks thick(size);
            Each(blocks, [&](int x, int y, int z) {
                if (!FullCube(blocks, x, y, z)) return;
                for (int corner = 0; corner < 8; ++corner) thick.Fill(x + (corner & 1), y + (corner >> 1 & 1), z + (corner >> 2));
            });
            std::vector<int> part(count, -1);
            std::vector<int> from(count, -1);
            std::vector<int> joined;
            std::vector<int> queue;
            for (int start = 0; start < count; ++start) {
                if (part[start] >= 0 || !thick.filled[start]) continue;
                const int number = static_cast<int>(joined.size());
                joined.push_back(number);
                part[start] = number;
                std::size_t next = queue.size();
                for (queue.push_back(start); next < queue.size(); ++next) {
                    around(queue[next], 1, [&](int beside) {
                        if (part[beside] >= 0 || !thick.filled[beside]) return;
                        part[beside] = number;
                        queue.push_back(beside);
                    });
                }
            }
            if (joined.size() < 2) return;
            const auto root = [&](int number) {
                while (joined[number] != number) number = joined[number];
                return number;
            };
            std::vector<std::array<int, 2>> links;
            for (std::size_t next = 0; next < queue.size(); ++next) {
                const int index = queue[next];
                around(index, 3, [&](int beside) {
                    if (part[beside] < 0) {
                        if (!blocks.filled[beside] && !skin.filled[beside]) return;
                        part[beside] = part[index];
                        from[beside] = index;
                        queue.push_back(beside);
                        return;
                    }
                    const int left = root(part[index]);
                    const int right = root(part[beside]);
                    if (left == right) return;
                    joined[left] = right;
                    links.push_back({index, beside});
                    for (const int end : {index, beside}) for (int at = end; from[at] >= 0; at = from[at]) links.push_back({at, from[at]});
                });
            }
            for (const auto& [first, second] : links) {
                const std::array<int, 3> one = place(first);
                const std::array<int, 3> two = place(second);
                std::array<int, 3> best{};
                int most = -1;
                for (int corner = 0; corner < 8; ++corner) {
                    std::array<int, 3> low{};
                    for (int i = 0; i < 3; ++i) low[i] = one[i] == two[i] ? one[i] - (corner >> i & 1) : std::min(one[i], two[i]);
                    if (!blocks.Inside(low[0], low[1], low[2]) || !blocks.Inside(low[0] + 1, low[1] + 1, low[2] + 1)) continue;
                    int filled = 0;
                    for (int piece = 0; piece < 8; ++piece) filled += blocks.At(low[0] + (piece & 1), low[1] + (piece >> 1 & 1), low[2] + (piece >> 2));
                    if (filled <= most) continue;
                    most = filled;
                    best = low;
                }
                for (int piece = 0; piece < 8 && most >= 0; ++piece) blocks.Fill(best[0] + (piece & 1), best[1] + (piece >> 1 & 1), best[2] + (piece >> 2));
            }
        }

        const char* SkipBlanks(const char* at) {
            while (*at == ' ' || *at == '\t') ++at;
            return at;
        }

        bool ReadNumbers(const char*& at, std::array<float, 3>& numbers) {
            for (float& number : numbers) {
                at = SkipBlanks(at);
                if (*at == '\n' || *at == '\r' || *at == 0) return false;
                char* next = nullptr;
                number = std::strtof(at, &next);
                if (next == at || !std::isfinite(number)) return false;
                at = next;
            }
            return true;
        }

        void AddFace(Model& model, const std::array<float, 3> (&corners)[3]) {
            const int first = static_cast<int>(model.points.size());
            for (const auto& corner : corners) model.points.push_back({corner[0], corner[2], -corner[1]});
            model.faces.push_back({first, first + 1, first + 2});
        }

        struct Crossing {
            int column;
            float at;
            int way;
        };

        using Spot = std::array<double, 2>;

        double Side(Spot from, Spot to, Spot point) {
            const bool flipped = to < from;
            if (flipped) std::swap(from, to);
            const double side = (to[0] - from[0]) * (point[1] - from[1]) - (to[1] - from[1]) * (point[0] - from[0]);
            return flipped ? -side : side;
        }

        std::vector<Crossing> Cross(const Model& model, const std::vector<std::array<float, 3>>& points, const std::array<int, 3>& size, int axis) {
            constexpr double kShift[2] = {0.5137, 0.5071};
            const int u = (axis + 1) % 3;
            const int v = (axis + 2) % 3;
            std::vector<Crossing> crossings;
            for (const auto& face : model.faces) {
                const std::array<float, 3>* corners[3] = {&points[face[0]], &points[face[1]], &points[face[2]]};
                Spot flat[3];
                for (int i = 0; i < 3; ++i) flat[i] = {(*corners[i])[u], (*corners[i])[v]};
                const double area = Side(flat[0], flat[1], flat[2]);
                if (area == 0.0) continue;
                int low[2];
                int high[2];
                for (int i = 0; i < 2; ++i) {
                    low[i] = std::max(0, static_cast<int>(std::ceil(std::min({flat[0][i], flat[1][i], flat[2][i]}) - kShift[i])));
                    high[i] = std::min(size[i == 0 ? u : v] - 1, static_cast<int>(std::floor(std::max({flat[0][i], flat[1][i], flat[2][i]}) - kShift[i])));
                }
                for (int j = low[1]; j <= high[1]; ++j) {
                    for (int i = low[0]; i <= high[0]; ++i) {
                        const Spot ray{i + kShift[0], j + kShift[1]};
                        const double parts[3] = {Side(flat[1], flat[2], ray), Side(flat[2], flat[0], ray), Side(flat[0], flat[1], ray)};
                        const bool inside = area > 0.0 ? parts[0] > 0.0 && parts[1] > 0.0 && parts[2] > 0.0 : parts[0] < 0.0 && parts[1] < 0.0 && parts[2] < 0.0;
                        if (!inside) continue;
                        const double at = (parts[0] * (*corners[0])[axis] + parts[1] * (*corners[1])[axis] + parts[2] * (*corners[2])[axis]) / (parts[0] + parts[1] + parts[2]);
                        crossings.push_back({j * size[u] + i, static_cast<float>(at), area > 0.0 ? 1 : -1});
                    }
                }
            }
            std::sort(crossings.begin(), crossings.end(), [](const Crossing& a, const Crossing& b) { return a.column != b.column ? a.column < b.column : a.at < b.at; });
            return crossings;
        }

        void Vote(const Model& model, const std::vector<std::array<float, 3>>& points, const std::array<int, 3>& size, int axis, std::vector<std::int8_t>& votes) {
            const std::vector<Crossing> crossings = Cross(model, points, size, axis);
            const int u = (axis + 1) % 3;
            const int v = (axis + 2) % 3;
            std::size_t next = 0;
            for (int column = 0; column < size[u] * size[v]; ++column) {
                const std::size_t first = next;
                int total = 0;
                while (next < crossings.size() && crossings[next].column == column) total += crossings[next++].way;
                const bool windings = total == 0;
                if (!windings && (next - first) % 2 != 0) continue;
                std::size_t passed = first;
                int depth = 0;
                std::array<int, 3> cell{};
                cell[u] = column % size[u];
                cell[v] = column / size[u];
                for (cell[axis] = 0; cell[axis] < size[axis]; ++cell[axis]) {
                    while (passed < next && crossings[passed].at < static_cast<float>(cell[axis]) + 0.5f) depth += windings ? crossings[passed++].way : (++passed, 1);
                    const bool inside = windings ? depth != 0 : depth % 2 != 0;
                    votes[(static_cast<std::size_t>(cell[2]) * size[1] + cell[1]) * size[0] + cell[0]] += inside ? 1 : -1;
                }
            }
        }

        Blocks Skin(const Model& model, const std::vector<std::array<float, 3>>& points, Room size) {
            Blocks skin(size);
            for (const auto& face : model.faces) {
                const auto& a = points[face[0]];
                const auto& b = points[face[1]];
                const auto& c = points[face[2]];
                float longest = 0.0f;
                for (int i = 0; i < 3; ++i) longest = std::max({longest, std::fabs(a[i] - b[i]), std::fabs(b[i] - c[i]), std::fabs(c[i] - a[i])});
                const int steps = std::max(1, static_cast<int>(std::ceil(longest * 2.0f)));
                for (int i = 0; i <= steps; ++i) {
                    for (int j = 0; i + j <= steps; ++j) {
                        const float s = static_cast<float>(i) / steps;
                        const float t = static_cast<float>(j) / steps;
                        int cell[3];
                        const int most[3] = {size.width - 1, size.height - 1, size.depth - 1};
                        for (int n = 0; n < 3; ++n) cell[n] = std::clamp(static_cast<int>(std::floor(a[n] + (b[n] - a[n]) * s + (c[n] - a[n]) * t)), 0, most[n]);
                        skin.Fill(cell[0], cell[1], cell[2]);
                    }
                }
            }
            return skin;
        }

        struct Point {
            float x;
            float y;
            float z;
        };

        float Square(float value) { return value * value; }

        bool Ball(Point p, Point middle, Point radius) {
            return Square((p.x - middle.x) / radius.x) + Square((p.y - middle.y) / radius.y) + Square((p.z - middle.z) / radius.z) < 1.0f;
        }

        bool Box(Point p, Point middle, Point half) {
            return std::fabs(p.x - middle.x) < half.x && std::fabs(p.y - middle.y) < half.y && std::fabs(p.z - middle.z) < half.z;
        }

        bool SoftBox(Point p, Point middle, Point half, float round) {
            const float x = std::max(std::fabs(p.x - middle.x) - half.x + round, 0.0f);
            const float y = std::max(std::fabs(p.y - middle.y) - half.y + round, 0.0f);
            const float z = std::max(std::fabs(p.z - middle.z) - half.z + round, 0.0f);
            return x * x + y * y + z * z < round * round;
        }

        bool Stick(Point p, Point from, Point to, float start, float end) {
            const Point along{to.x - from.x, to.y - from.y, to.z - from.z};
            const Point away{p.x - from.x, p.y - from.y, p.z - from.z};
            const float length = along.x * along.x + along.y * along.y + along.z * along.z;
            const float t = std::clamp((along.x * away.x + along.y * away.y + along.z * away.z) / length, 0.0f, 1.0f);
            const float radius = start + (end - start) * t;
            return Square(away.x - along.x * t) + Square(away.y - along.y * t) + Square(away.z - along.z * t) < radius * radius;
        }

        float Flat(float a, float b) { return std::sqrt(a * a + b * b); }

        bool Monkey(Point p) {
            p.x = std::fabs(p.x);
            if (Ball(p, {4.0f, 15.6f, 12.4f}, {2.2f, 2.7f, 3.8f}) || Ball(p, {1.9f, 10.6f, 14.8f}, {1.3f, 1.2f, 2.4f}) || Ball(p, {13.4f, 15.0f, 2.4f}, {1.9f, 3.0f, 2.6f})) return false;
            if (p.z > 8.5f && p.x < 6.2f && std::fabs(p.y - 5.6f - p.x * p.x * 0.05f) < 1.05f) return false;
            return Ball(p, {0.0f, 15.0f, -1.0f}, {11.0f, 12.5f, 11.0f}) || Ball(p, {12.2f, 15.0f, -0.4f}, {3.3f, 5.2f, 2.8f}) || Ball(p, {0.0f, 7.6f, 6.6f}, {8.6f, 6.8f, 7.0f})
                   || Ball(p, {4.0f, 15.4f, 6.6f}, {5.0f, 5.2f, 4.6f}) || Stick(p, {0.0f, 20.4f, 9.0f}, {6.4f, 19.8f, 7.0f}, 2.1f, 1.8f);
        }

        bool Banana(Point p) {
            constexpr float kHigh = 27.0f;
            constexpr float kBend = 20.0f;
            const float angle = std::atan2(p.x, kHigh - p.y);
            const float across = Flat(Flat(p.x, kHigh - p.y) - kBend, p.z);
            const float along = angle / 0.78f;
            if (along > 1.0f) return along < 1.18f && across < 1.7f;
            if (along < -1.0f) return along > -1.05f && across < 1.4f;
            return across < 1.6f + 3.6f * std::sqrt(std::max(0.0f, 1.0f - along * along * std::fabs(along)));
        }

        bool Burger(Point p) {
            const float out = Flat(p.x, p.z);
            const float angle = std::atan2(p.z, p.x);
            if (p.y < 5.0f) return out < 12.6f - Square(std::max(0.0f, 2.6f - p.y)) * 0.5f;
            if (p.y < 6.0f) return out < 11.0f;
            if (p.y < 10.0f) return out < 13.6f;
            if (p.y < 12.0f) return SoftBox(p, {0.0f, 11.0f, 0.0f}, {12.6f, 5.0f, 12.6f}, 1.0f) || out < 11.0f;
            if (p.y < 14.0f) return out < 12.9f + 1.4f * std::cos(angle * 9.0f);
            if (p.y < 15.0f) return out < 11.0f;
            if (Ball(p, {0.0f, 15.0f, 0.0f}, {12.9f, 9.0f, 12.9f})) return true;
            for (int i = 0; i < 9; ++i) {
                const float turn = static_cast<float>(i) * 2.4f;
                const float far = 2.8f * std::sqrt(static_cast<float>(i));
                const float top = 15.0f + 9.0f * std::sqrt(1.0f - Square(far / 12.9f));
                if (Ball(p, {std::cos(turn) * far, top, std::sin(turn) * far}, {1.3f, 1.1f, 1.3f})) return true;
            }
            return false;
        }

        bool Heart(Point p) {
            const float x = p.x / 13.0f;
            const float y = (p.y - 12.4f) / 12.6f;
            const float z = p.z / 12.2f;
            const float round = x * x + 2.25f * z * z + y * y - 1.0f;
            return round * round * round - (x * x + 0.1125f * z * z) * y * y * y < 0.0f;
        }

        bool Star(Point p) {
            const float x = p.x;
            const float y = p.y - 13.6f;
            const float slice = kPi / 5.0f;
            const float angle = std::fabs(std::remainder(std::atan2(x, y), slice * 2.0f));
            const float far = Flat(x, y);
            constexpr float kTip = 16.4f;
            constexpr float kDent = 7.6f;
            const float edge = kTip * kDent * std::sin(slice) / (kTip * std::sin(angle) + kDent * std::sin(slice - angle));
            return far < edge && std::fabs(p.z) < 1.4f + 3.6f * (1.0f - far / edge);
        }

        bool Smiley(Point p) {
            const Point middle{0.0f, 15.0f, 0.0f};
            if (!Ball(p, middle, {15.0f, 15.0f, 15.0f})) return false;
            if (p.z < 0.0f || Ball(p, middle, {12.0f, 12.0f, 12.0f})) return true;
            if (Ball({std::fabs(p.x), p.y, 0.0f}, {5.0f, 19.6f, 0.0f}, {2.2f, 3.8f, 1.0f})) return false;
            const float far = Flat(p.x, p.y - 15.4f);
            return !(p.y < 13.2f && far > 6.9f && far < 10.1f);
        }

        bool Skull(Point p) {
            p.x = std::fabs(p.x);
            if (Ball(p, {4.8f, 14.4f, 11.0f}, {3.5f, 3.6f, 6.5f})) return false;
            if (p.z > 5.0f && p.y > 7.6f && p.y < 11.6f && p.x < 0.6f + (11.6f - p.y) * 0.45f) return false;
            if (p.z > 5.5f && p.y < 4.6f && (std::fabs(p.x - 2.0f) < 0.6f || std::fabs(p.x - 5.0f) < 0.6f)) return false;
            return Ball(p, {0.0f, 18.4f, -1.2f}, {11.8f, 11.2f, 12.6f}) || SoftBox(p, {0.0f, 5.4f, 4.0f}, {7.0f, 5.4f, 6.4f}, 2.4f) || Ball(p, {7.8f, 10.6f, 5.6f}, {3.4f, 2.8f, 4.6f});
        }

        bool Crown(Point p) {
            const float out = Flat(p.x, p.z);
            const float turn = std::remainder(std::atan2(p.x, p.z), kPi / 4.0f) / (kPi / 8.0f);
            if (Ball({turn * 4.6f, p.y, out}, {0.0f, 18.6f, 12.2f}, {2.4f, 2.4f, 2.4f})) return true;
            if (p.y < 3.0f) return out < 14.0f && out > 9.8f;
            if (Ball({turn * 4.6f, p.y, out}, {0.0f, 6.6f, 13.4f}, {1.7f, 1.9f, 1.8f})) return true;
            return out < 13.2f && out > 10.6f && p.y < 8.0f + 10.5f * (1.0f - std::fabs(turn));
        }

        bool Rocket(Point p) {
            const float out = Flat(p.x, p.z);
            const float ring = Flat(p.x, p.y - 19.0f);
            if (p.z > 0.0f && ring < 2.0f && out > 3.0f) return false;
            if (p.z > 0.0f && Flat(ring - 2.9f, out - 5.3f) < 1.1f) return true;
            if (p.y > 4.0f && p.y < 32.0f && out < 5.4f * std::sqrt(std::max(0.0f, 1.0f - Square((p.y - 14.0f) / (p.y > 14.0f ? 17.0f : 22.0f))))) return true;
            if (p.y >= 2.0f && p.y <= 4.4f && out < 3.4f) return true;
            const float fin = std::min(std::fabs(p.x), std::fabs(p.z));
            return fin < 1.1f && out > 3.0f && out < 9.4f && p.y < 13.0f - (out - 3.0f) * 0.9f && p.y > (out - 5.0f) * 0.2f - 0.6f + (out < 5.0f ? 4.0f : 0.0f);
        }

        bool Donut(Point p) {
            const float x = p.x;
            const float y = p.y - 15.5f;
            const float out = Flat(x, y);
            const float angle = std::atan2(y, x);
            const float across = Flat(out - 9.6f, p.z);
            if (across < 4.6f) return true;
            if (p.z > 0.6f + 1.4f * std::sin(angle * 7.0f) && across < 5.9f) return true;
            for (int i = 0; i < 12; ++i) {
                const float turn = static_cast<float>(i) * kPi / 6.0f;
                const float far = 9.6f + (i % 2 == 0 ? 2.2f : -2.2f);
                const Point middle{std::cos(turn) * far, std::sin(turn) * far, 6.0f};
                const float lean = turn + static_cast<float>(i) * 1.1f;
                const Point half{std::cos(lean) * 1.3f, std::sin(lean) * 1.3f, 0.0f};
                if (Stick({x, y, p.z}, {middle.x - half.x, middle.y - half.y, middle.z}, {middle.x + half.x, middle.y + half.y, middle.z}, 1.1f, 1.1f)) return true;
            }
            return false;
        }

        bool Duck(Point p) {
            p.z = std::fabs(p.z);
            if (Ball(p, {8.6f, 21.0f, 6.2f}, {1.3f, 1.4f, 2.2f})) return false;
            return Ball(p, {-1.5f, 7.0f, 0.0f}, {12.0f, 7.2f, 9.0f}) || Ball(p, {5.0f, 19.0f, 0.0f}, {7.0f, 7.0f, 6.6f}) || Ball(p, {12.6f, 17.8f, 0.0f}, {4.4f, 1.5f, 3.6f})
                   || Stick(p, {-9.0f, 9.0f, 0.0f}, {-13.4f, 14.0f, 0.0f}, 4.6f, 1.3f) || Ball(p, {-3.4f, 8.6f, 8.4f}, {5.6f, 3.4f, 2.0f}) || Stick(p, {3.4f, 11.0f, 0.0f}, {4.4f, 15.0f, 0.0f}, 5.8f, 5.0f);
        }

        bool Sword(Point p) {
            const float x = std::fabs(p.x);
            const float z = std::fabs(p.z);
            if (p.y < 3.0f) return Ball(p, {0.0f, 1.8f, 0.0f}, {2.2f, 1.9f, 2.0f});
            if (p.y < 7.0f) return Flat(p.x, p.z) < 1.7f;
            if (p.y < 11.4f) return x < 7.0f && z < 1.9f && p.y > 7.0f + x * 0.1f;
            const float half = p.y < 26.0f ? 2.6f : 2.6f * (31.0f - p.y) / 5.0f;
            return x < half && z < 1.7f - x * 0.25f;
        }

        bool Castle(Point p) {
            const float x = std::fabs(p.x);
            const float z = std::fabs(p.z);
            const auto notch = [](float along) { return std::fmod(along + 100.0f, 4.0f) < 2.0f; };
            const float tower = Flat(x - 11.6f, z - 11.6f);
            if (tower < 4.0f) return p.y < 15.0f || (tower > 2.0f && p.y < 17.0f && notch(std::atan2(z - 11.6f, x - 11.6f) * 5.1f));
            if (p.y < 1.0f && x < 12.0f && z < 12.0f) return true;
            if (p.z > 0.0f && x < 2.5f && (p.y < 5.0f || Flat(x, p.y - 5.0f) < 2.5f) && z > 4.0f) return false;
            if (x < 5.0f && z < 5.0f) return (x > 2.9f || z > 2.9f || p.y > 16.0f) && (p.y < 18.0f || (p.y < 20.0f && std::max(x, z) > 2.9f && notch(p.x + 1.0f) == notch(p.z + 1.0f)));
            const float wall = std::max(x, z);
            const float along = x > z ? p.z : p.x;
            return wall > 10.4f && wall < 12.8f && std::min(x, z) < 11.0f && (p.y < 9.0f || (p.y < 11.0f && notch(along + 1.0f)));
        }

        bool Mushroom(Point p) {
            const float out = Flat(p.x, p.z);
            if (p.y < 13.0f) return out < 4.6f + Square(p.y - 7.0f) * 0.05f || (p.y > 10.6f && out < 12.8f);
            if (!Ball(p, {0.0f, 12.0f, 0.0f}, {13.4f, 13.6f, 13.4f})) return false;
            for (int i = 0; i < 6; ++i) {
                const float turn = static_cast<float>(i) * kPi / 3.0f + kPi / 2.0f;
                if (Ball(p, {std::cos(turn) * 10.4f, 20.0f, std::sin(turn) * 10.4f}, {3.0f, 3.0f, 3.0f})) return false;
            }
            return !Ball(p, {0.0f, 26.4f, 0.0f}, {3.6f, 2.4f, 3.6f});
        }

        bool Dice(Point p) {
            if (!SoftBox(p, {0.0f, 12.5f, 0.0f}, {12.5f, 12.5f, 12.5f}, 3.0f)) return false;
            const float y = p.y - 12.5f;
            const auto pip = [](float a, float b, float height, std::initializer_list<std::array<float, 2>> places) {
                return std::any_of(places.begin(), places.end(), [&](const auto& place) { return Ball({a, b, height}, {place[0], place[1], 12.8f}, {2.5f, 2.5f, 2.6f}); });
            };
            constexpr float f = 6.0f;
            return !pip(p.x, y, p.z, {{-f, -f}, {-f, f}, {0.0f, 0.0f}, {f, -f}, {f, f}}) && !pip(p.x, y, -p.z, {{-f, f}, {f, -f}}) && !pip(p.z, y, p.x, {{-f, -f}, {0.0f, 0.0f}, {f, f}})
                   && !pip(p.z, y, -p.x, {{-f, -f}, {-f, f}, {f, -f}, {f, f}}) && !pip(p.x, p.z, y, {{0.0f, 0.0f}}) && !pip(p.x, p.z, -y, {{-f, -f}, {-f, 0.0f}, {-f, f}, {f, -f}, {f, 0.0f}, {f, f}});
        }

        bool Pyramid(Point p) {
            const float step = std::floor(p.y / 2.0f);
            return std::max(std::fabs(p.x), std::fabs(p.z)) < 15.5f - step * 2.0f;
        }

        bool Round(Point p) { return Ball(p, {0.0f, 15.5f, 0.0f}, {15.5f, 15.5f, 15.5f}); }

        struct Design {
            const char* name;
            float width;
            float height;
            float depth;
            float middle;
            bool (*inside)(Point);
        };

        constexpr Design kDesigns[] = {
                {"Monkey", 31.0f, 27.5f, 25.0f, 0.8f, Monkey},
                {"Banana", 31.0f, 17.0f, 11.0f, 0.0f, Banana},
                {"Burger", 29.0f, 25.0f, 29.0f, 0.0f, Burger},
                {"Heart", 30.0f, 28.0f, 17.0f, 0.0f, Heart},
                {"Star", 31.0f, 30.0f, 10.0f, 0.0f, Star},
                {"Smiley", 30.0f, 30.0f, 30.0f, 0.0f, Smiley},
                {"Skull", 24.0f, 30.0f, 26.0f, -0.8f, Skull},
                {"Crown", 30.0f, 21.0f, 30.0f, 0.0f, Crown},
                {"Rocket", 19.0f, 31.0f, 19.0f, 0.0f, Rocket},
                {"Donut", 31.0f, 31.0f, 12.0f, 1.2f, Donut},
                {"Duck", 31.0f, 26.0f, 21.0f, 0.0f, Duck},
                {"Sword", 14.0f, 31.0f, 4.0f, 0.0f, Sword},
                {"Castle", 31.0f, 20.0f, 31.0f, 0.0f, Castle},
                {"Mushroom", 27.0f, 26.0f, 27.0f, 0.0f, Mushroom},
                {"Dice", 25.0f, 25.0f, 25.0f, 0.0f, Dice},
                {"Pyramid", 31.0f, 16.0f, 31.0f, 0.0f, Pyramid},
                {"Ball", 31.0f, 31.0f, 31.0f, 0.0f, Round},
        };

        struct Letter {
            char symbol;
            int width;
            const char* strokes;
        };

        constexpr Letter kLetters[] = {
                {'A', 4, "0006284640 0343"}, {'B', 4, "0008384745340400 3443413000"}, {'C', 4, "4818070110 1040"}, {'D', 4, "000838474130 3000"}, {'E', 4, "48080040 0434"},
                {'F', 4, "480800 0434"}, {'G', 4, "481807011040 404434"}, {'H', 4, "0008 4048 0444"}, {'I', 0, "0008"}, {'J', 4, "484130100102"},
                {'K', 4, "0008 480440"}, {'L', 4, "080040"}, {'M', 6, "0008356860"}, {'N', 5, "00085058"}, {'O', 4, "100107183847413010"},
                {'P', 4, "00083847453404"}, {'Q', 5, "100107183847413010 3250"}, {'R', 4, "00083847453404 2440"}, {'S', 4, "4818070514344341 413000"}, {'T', 4, "0848 2820"},
                {'U', 4, "080110304148"}, {'V', 4, "0803204348"}, {'W', 6, "0800336068"}, {'X', 4, "0048 0840"}, {'Y', 4, "0806244648 2420"},
                {'Z', 4, "08480040"}, {'0', 4, "100107183847413010"}, {'1', 4, "062820 0040"}, {'2', 4, "07183847450040"}, {'3', 4, "083847453414 3443413000"},
                {'4', 4, "080444 4840"}, {'5', 4, "4808043443413000"}, {'6', 4, "4818070110304143 433404"}, {'7', 4, "084810"}, {'8', 4, "100107183847413010 0444"},
                {'9', 4, "4414050718384741 413000"}, {'!', 1, "0818140408 0010110100"}, {'?', 4, "071838474524 1020211110"}, {'.', 1, "0010110100"}, {',', 1, "110100"},
                {'-', 3, "0434"}, {'+', 6, "0464 3137"}, {'\'', 0, "0806"}, {'"', 4, "0806 4846"}, {':', 1, "0010110100 0515160605"},
                {'/', 4, "0048"}, {'_', 4, "0040"}, {'=', 4, "0242 0646"}, {'(', 2, "28060220"}, {')', 2, "08262200"},
                {'<', 5, "570451"}, {'>', 5, "075401"}, {'#', 5, "1018 4048 0252 0656"}, {'*', 6, "0266 0662 3137"},
        };

        const Letter* FindLetter(char symbol) {
            if (symbol >= 'a' && symbol <= 'z') symbol = static_cast<char>(symbol - 'a' + 'A');
            for (const Letter& letter : kLetters) if (letter.symbol == symbol) return &letter;
            return nullptr;
        }

        struct Pen {
            int height;
            int thick;
            float across;
            float up;
            int gap;
            int space;
            int rows;

            Pen(int height, float narrow)
                    : height(height), thick(std::max(kThinnest, static_cast<int>(std::lround(static_cast<float>(height) * 0.2f)))), across(0.0f), up(static_cast<float>(height - thick) / 8.0f),
                      gap(std::max(1, static_cast<int>(std::lround(up * 1.3f)))), space(std::max(3, static_cast<int>(std::lround(up * 3.0f)))), rows(std::max(2, static_cast<int>(std::lround(up * 2.0f)))) {
                across = std::max(up, 1.0f) * narrow;
            }

            int Width(const Letter& letter) const { return static_cast<int>(std::lround(static_cast<float>(letter.width) * across)) + thick; }

            int Width(const std::string& line) const {
                int width = 0;
                for (const char symbol : line) {
                    const Letter* letter = FindLetter(symbol);
                    width += letter ? Width(*letter) + gap : space;
                }
                return line.empty() ? 0 : width - gap;
            }
        };

        struct Word {
            std::string text;
            bool glued = false;
        };

        std::vector<Word> Words(const std::string& text) {
            std::vector<Word> words;
            bool open = false;
            bool glued = false;
            for (const char symbol : text) {
                if (!FindLetter(symbol)) {
                    open = false;
                    glued = false;
                    continue;
                }
                if (!open) words.push_back({"", glued});
                words.back().text += symbol;
                glued = symbol == '.' || symbol == '-' || symbol == '_' || symbol == '/' || symbol == ',' || symbol == ':';
                open = !glued;
            }
            return words;
        }

        std::size_t Parts(const std::string& word, const Pen& pen, int width) {
            for (std::size_t parts = 1; parts < word.size(); ++parts) {
                bool fits = true;
                for (std::size_t i = 0; i < parts && fits; ++i) {
                    const std::size_t first = (word.size() * i + parts - 1) / parts;
                    fits = pen.Width(word.substr(first, (word.size() * (i + 1) + parts - 1) / parts - first)) <= width;
                }
                if (fits) return parts;
            }
            return word.size();
        }

        std::vector<std::string> Wrap(const std::vector<Word>& words, const Pen& pen, int width, bool split) {
            std::vector<std::string> lines;
            for (const auto& [word, glued] : words) {
                const std::string longer = lines.empty() ? "" : lines.back() + (glued ? "" : " ") + word;
                if (!lines.empty() && pen.Width(longer) <= width) {
                    lines.back() = longer;
                    continue;
                }
                const std::size_t parts = split ? Parts(word, pen, width) : 1;
                for (std::size_t i = 0; i < parts; ++i) {
                    const std::size_t first = (word.size() * i + parts - 1) / parts;
                    lines.push_back(word.substr(first, (word.size() * (i + 1) + parts - 1) / parts - first));
                }
            }
            return lines;
        }

        bool Fits(const std::vector<std::string>& lines, const Pen& pen, Room room) {
            const int count = static_cast<int>(lines.size());
            if (count * pen.height + (count - 1) * pen.rows > room.height) return false;
            return std::all_of(lines.begin(), lines.end(), [&](const std::string& line) { return pen.Width(line) <= room.width; });
        }

        void Draw(Blocks& blocks, const Letter& letter, const Pen& pen, int left, int low) {
            const float half = static_cast<float>(pen.thick) * 0.5f;
            const auto spot = [&](const char* at) {
                return std::array<float, 2>{static_cast<float>(left + std::lround(static_cast<float>(at[0] - '0') * pen.across)) + half, static_cast<float>(low + std::lround(static_cast<float>(at[1] - '0') * pen.up)) + half};
            };
            const auto dab = [&](float x, float y) {
                for (int j = static_cast<int>(std::floor(y - half)); static_cast<float>(j) < y + half; ++j) {
                    for (int i = static_cast<int>(std::floor(x - half)); static_cast<float>(i) < x + half; ++i) {
                        if (std::fabs(static_cast<float>(i) + 0.5f - x) >= half - 0.01f || std::fabs(static_cast<float>(j) + 0.5f - y) >= half - 0.01f) continue;
                        for (int k = 0; k < blocks.size.depth; ++k) blocks.Fill(i, j, k);
                    }
                }
            };
            for (const char* at = letter.strokes; at[0] && at[1]; at += 2) {
                if (*at == ' ') ++at;
                const std::array<float, 2> from = spot(at);
                const bool ends = !at[2] || at[2] == ' ' || !at[3];
                const std::array<float, 2> to = ends ? from : spot(at + 2);
                const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(to[0] - from[0]), std::fabs(to[1] - from[1])) * 8.0f)));
                for (int i = 0; i <= steps; ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(steps);
                    dab(from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t);
                }
            }
        }
    }

    int Blocks::Count() const { return static_cast<int>(std::count(filled.begin(), filled.end(), 1)); }

    bool Blocks::Shows() const {
        for (int z = 0; z <= size.depth; ++z) {
            for (int y = 0; y <= size.height; ++y) {
                for (int x = 0; x <= size.width; ++x) {
                    int around = 0;
                    for (int corner = 0; corner < 8; ++corner) around += At(x - (corner & 1), y - (corner >> 1 & 1), z - (corner >> 2));
                    if (around >= 5) return true;
                }
            }
        }
        return false;
    }

    Blocks Blocks::Turned(int quarters) const {
        quarters = ((quarters % 4) + 4) % 4;
        if (quarters == 0) return *this;
        Blocks turned(quarters % 2 == 0 ? size : Room{size.depth, size.height, size.width});
        Each(*this, [&](int x, int y, int z) {
            if (!At(x, y, z)) return;
            if (quarters == 1) turned.Fill(z, y, size.width - 1 - x);
            else if (quarters == 2) turned.Fill(size.width - 1 - x, y, size.depth - 1 - z);
            else turned.Fill(size.depth - 1 - z, y, x);
        });
        return turned;
    }

    std::optional<Model> ReadObj(const std::string& text) {
        Model model;
        std::vector<int> corners;
        const char* at = text.c_str();
        while (*at) {
            at = SkipBlanks(at);
            if (at[0] == 'v' && (at[1] == ' ' || at[1] == '\t')) {
                std::array<float, 3> point{};
                if (!ReadNumbers(++at, point)) return std::nullopt;
                model.points.push_back(point);
            } else if (at[0] == 'f' && (at[1] == ' ' || at[1] == '\t')) {
                corners.clear();
                for (at = SkipBlanks(at + 1); *at && *at != '\n' && *at != '\r' && *at != '#'; at = SkipBlanks(at)) {
                    char* next = nullptr;
                    const long number = std::strtol(at, &next, 10);
                    const long count = static_cast<long>(model.points.size());
                    const long index = number < 0 ? count + number : number - 1;
                    if (next == at || number == 0 || index < 0) return std::nullopt;
                    corners.push_back(static_cast<int>(std::min<long>(index, std::numeric_limits<int>::max())));
                    for (at = next; *at && *at != ' ' && *at != '\t' && *at != '\n' && *at != '\r';) ++at;
                }
                for (std::size_t i = 2; i < corners.size(); ++i) model.faces.push_back({corners[0], corners[i - 1], corners[i]});
                if (model.faces.size() > kMostFaces) return std::nullopt;
            }
            while (*at && *at != '\n') ++at;
            if (*at) ++at;
        }
        const int count = static_cast<int>(model.points.size());
        for (const auto& face : model.faces) for (const int corner : face) if (corner >= count) return std::nullopt;
        if (model.faces.empty()) return std::nullopt;
        return model;
    }

    std::optional<Model> ReadStl(const std::string& data) {
        constexpr std::size_t kStart = 84;
        constexpr std::size_t kFace = 50;
        Model model;
        std::uint32_t count = 0;
        if (data.size() >= kStart) std::memcpy(&count, data.data() + 80, sizeof count);
        std::array<float, 3> corners[3];
        if (count > 0 && data.size() >= kStart + static_cast<std::uint64_t>(count) * kFace) {
            if (count > kMostFaces) return std::nullopt;
            for (std::uint32_t i = 0; i < count; ++i) {
                std::memcpy(corners, data.data() + kStart + i * kFace + 12, sizeof corners);
                for (const auto& corner : corners) for (const float number : corner) if (!std::isfinite(number)) return std::nullopt;
                AddFace(model, corners);
            }
            return model;
        }
        int corner = 0;
        for (const char* at = std::strstr(data.c_str(), "vertex"); at; at = std::strstr(at, "vertex")) {
            at += 6;
            if (!ReadNumbers(at, corners[corner])) return std::nullopt;
            corner = (corner + 1) % 3;
            if (corner == 0) AddFace(model, corners);
            if (model.faces.size() > kMostFaces) return std::nullopt;
        }
        if (model.faces.empty() || corner != 0) return std::nullopt;
        return model;
    }

    Blocks FromModel(const Model& model, Room room) {
        if (model.faces.empty() || std::min({room.width, room.height, room.depth}) < kThinnest) return {};
        std::array<float, 3> low = model.points[model.faces.front()[0]];
        std::array<float, 3> high = low;
        for (const auto& face : model.faces) {
            for (const int corner : face) {
                for (int i = 0; i < 3; ++i) {
                    low[i] = std::min(low[i], model.points[corner][i]);
                    high[i] = std::max(high[i], model.points[corner][i]);
                }
            }
        }
        const std::array<int, 3> most{room.width, room.height, room.depth};
        float scale = std::numeric_limits<float>::max();
        for (int i = 0; i < 3; ++i) if (high[i] - low[i] > 0.0f) scale = std::min(scale, static_cast<float>(most[i]) / (high[i] - low[i]));
        if (scale == std::numeric_limits<float>::max() || !std::isfinite(scale)) return {};
        std::array<int, 3> size{};
        std::array<float, 3> start{};
        for (int i = 0; i < 3; ++i) {
            const float length = (high[i] - low[i]) * scale;
            size[i] = std::clamp(static_cast<int>(std::ceil(length - 0.01f)), kThinnest, most[i]);
            start[i] = i == 1 ? 0.0f : (static_cast<float>(size[i]) - length) * 0.5f;
        }
        std::vector<std::array<float, 3>> points(model.points.size());
        for (std::size_t n = 0; n < points.size(); ++n) for (int i = 0; i < 3; ++i) points[n][i] = (model.points[n][i] - low[i]) * scale + start[i];
        const Room box{size[0], size[1], size[2]};
        Blocks blocks(box);
        std::vector<std::int8_t> votes(blocks.filled.size(), 0);
        for (int axis = 0; axis < 3; ++axis) Vote(model, points, size, axis, votes);
        for (std::size_t n = 0; n < votes.size(); ++n) blocks.filled[n] = votes[n] > 0;
        const Blocks skin = Skin(model, points, box);
        Thicken(blocks, skin);
        Bridge(blocks, skin);
        return blocks;
    }

    const std::vector<std::string>& ShapeNames() {
        static const std::vector<std::string> names = [] {
            std::vector<std::string> list;
            for (const Design& design : kDesigns) list.emplace_back(design.name);
            return list;
        }();
        return names;
    }

    Blocks FromShape(const std::string& name, Room room) {
        const auto design = std::find_if(std::begin(kDesigns), std::end(kDesigns), [&](const Design& entry) { return name == entry.name; });
        if (design == std::end(kDesigns) || std::min({room.width, room.height, room.depth}) < kThinnest) return {};
        const float scale = std::min({static_cast<float>(room.width) / design->width, static_cast<float>(room.height) / design->height, static_cast<float>(room.depth) / design->depth});
        const auto fit = [&](float length, int most) { return std::clamp(static_cast<int>(std::lround(length * scale)), kThinnest, most); };
        Blocks blocks({fit(design->width, room.width), fit(design->height, room.height), fit(design->depth, room.depth)});
        Blocks touched(blocks.size);
        constexpr int kSamples = 3;
        constexpr float kSmall = 0.33f;
        Each(blocks, [&](int x, int y, int z) {
            int inside = 0;
            for (int sample = 0; sample < kSamples * kSamples * kSamples; ++sample) {
                const auto place = [&](int cell, int part) { return static_cast<float>(cell) + (static_cast<float>(part) + 0.5f) / kSamples; };
                const Point point{(place(x, sample % kSamples) - static_cast<float>(blocks.size.width) * 0.5f) / scale, place(y, sample / kSamples % kSamples) / scale,
                                  (place(z, sample / kSamples / kSamples) - static_cast<float>(blocks.size.depth) * 0.5f) / scale + design->middle};
                inside += design->inside(point);
            }
            if (inside * 2 > kSamples * kSamples * kSamples) blocks.Fill(x, y, z);
            if (inside > 0) touched.Fill(x, y, z);
        });
        Thicken(blocks, scale < kSmall ? touched : Blocks(blocks.size));
        Bridge(blocks, touched);
        return blocks;
    }

    Blocks FromText(const std::string& text, Room room, int thickness, bool* cut) {
        constexpr int kSmallest = 9;
        constexpr int kLargest = 64;
        if (cut) *cut = false;
        const std::vector<Word> words = Words(text);
        if (words.empty() || room.depth < kThinnest || room.width < kThinnest * 3 || room.height < kSmallest) return {};
        Pen pen(kSmallest, 1.0f);
        std::vector<std::string> lines;
        for (const bool split : {false, true}) {
            for (int height = std::min(room.height, kLargest); height >= kSmallest && lines.empty(); --height) {
                for (const float narrow : {1.0f, 0.75f}) {
                    if (narrow < 1.0f && height <= kSmallest) continue;
                    const Pen next(height, narrow);
                    std::vector<std::string> wrapped = Wrap(words, next, room.width, split);
                    if (!Fits(wrapped, next, room)) continue;
                    pen = next;
                    lines = std::move(wrapped);
                    break;
                }
            }
        }
        if (lines.empty()) {
            if (cut) *cut = true;
            lines = Wrap(words, pen, room.width, true);
            while (!lines.empty() && static_cast<int>(lines.size()) * (pen.height + pen.rows) - pen.rows > room.height) lines.pop_back();
            if (lines.empty()) return {};
        }
        int width = 0;
        for (const std::string& line : lines) width = std::max(width, pen.Width(line));
        const int count = static_cast<int>(lines.size());
        Blocks blocks({std::min(width, room.width), count * pen.height + (count - 1) * pen.rows, std::clamp(thickness, kThinnest, room.depth)});
        for (int row = 0; row < count; ++row) {
            int left = (blocks.size.width - pen.Width(lines[row])) / 2;
            const int low = (count - 1 - row) * (pen.height + pen.rows);
            for (const char symbol : lines[row]) {
                const Letter* letter = FindLetter(symbol);
                if (letter) Draw(blocks, *letter, pen, left, low);
                left += letter ? pen.Width(*letter) + pen.gap : pen.space;
            }
        }
        return blocks;
    }
}
