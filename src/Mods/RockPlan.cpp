#include "RockPlan.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <utility>

namespace BloodedVR::Rock {
    namespace {
        struct Span {
            int low = 0;
            int high = 0;
        };

        Span Along(const Grid& grid, const Cell& axis) {
            const int far = (grid.Size() - Cell{1, 1, 1}).Along(axis);
            return {std::min(0, far), std::max(0, far)};
        }

        int Fit(int wanted, int length, Span span) { return std::max(span.low, std::min(wanted, span.high - length + 1)); }

        constexpr Cell kAxes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        constexpr float kSlack = 0.05f;
        constexpr int kIsland = 4;
        constexpr int kMound = 3;
        constexpr float kIslandCost = 12.0f;

        Cell Closest(const Frame& frame, Vector3 direction, const Cell& except) {
            Cell best;
            float most = -1.0f;
            for (const Cell& axis : kAxes) {
                if (axis.Along(except) != 0) continue;
                const Vector3 step = frame.Toward(axis);
                const float along = Vector3::Dot(step, direction) / step.magnitude();
                if (std::fabs(along) <= most) continue;
                most = std::fabs(along);
                best = along < 0.0f ? axis * -1 : axis;
            }
            return best;
        }

        using Spot = std::array<int, 3>;

        struct Side {
            int axis;
            bool far;
            float weight;
        };

        struct Column {
            int across;
            int upward;
            int depth;
        };

        constexpr Side kSides[] = {{2, true, 4.0f}, {2, false, 1.0f}, {0, true, 1.0f}, {0, false, 1.0f}, {1, true, 1.0f}, {1, false, 0.5f}};

        std::vector<int> Outline(const std::vector<Spot>& spots, const Spot& size, const Side& side) {
            const int first = (side.axis + 1) % 3;
            const int second = (side.axis + 2) % 3;
            std::vector<int> outer(size[first] * size[second], -1);
            for (const Spot& at : spots) {
                int& known = outer[at[second] * size[first] + at[first]];
                known = std::max(known, side.far ? at[side.axis] : size[side.axis] - 1 - at[side.axis]);
            }
            return outer;
        }

        struct Choice {
            Spot at;
            float shown = 0.0f;
        };

        std::vector<Column> Columns(const std::vector<Spot>& spots, const Spot& most, const Side& side) {
            const int width = most[(side.axis + 1) % 3];
            const std::vector<int> nearest = Outline(spots, most, side);
            std::vector<Column> columns;
            for (int index = 0; index < static_cast<int>(nearest.size()); ++index) {
                if (nearest[index] >= 0) columns.push_back({index % width, index / width, nearest[index]});
            }
            return columns;
        }

        Choice Hide(const Spot& most, const Spot& size, const std::vector<std::vector<int>>& cover, const std::vector<Spot>& core, const std::vector<Spot>& hill, int lowest) {
            constexpr float kThrough = 3.0f;
            constexpr float kMoved = 0.2f;
            constexpr float kBuried = 12.0f;
            constexpr int kAhead = 2;
            std::vector<std::vector<Column>> columns;
            for (const Side& side : kSides) columns.push_back(Columns(core, most, side));
            const std::vector<Column> slopes = Columns(hill, most, kSides[0]);
            const auto outermost = [&](std::size_t side, int across, int upward) {
                const int width = size[(kSides[side].axis + 1) % 3];
                const int height = size[(kSides[side].axis + 2) % 3];
                return across >= 0 && upward >= 0 && across < width && upward < height ? cover[side][upward * width + across] : -1;
            };
            const Spot middle{(most[0] - size[0]) / 2, (most[1] - size[1]) / 2, (most[2] - size[2]) / 2};
            Choice best{middle, std::numeric_limits<float>::max()};
            for (Spot at{middle[0], lowest, 0}; at[1] <= most[1] - size[1]; ++at[1]) {
                for (at[2] = 0; at[2] <= most[2] - size[2]; ++at[2]) {
                    float shown = kMoved * static_cast<float>(std::abs(at[1] - middle[1]) + std::abs(at[2] - middle[2]));
                    for (std::size_t i = 0; i < std::size(kSides); ++i) {
                        const auto& [axis, far, weight] = kSides[i];
                        const int start = far ? at[axis] : most[axis] - size[axis] - at[axis];
                        for (const auto& [across, upward, depth] : columns[i]) {
                            const int outer = outermost(i, across - at[(axis + 1) % 3], upward - at[(axis + 2) % 3]);
                            if (outer < 0) shown += weight;
                            else if (outer + start < depth) shown += weight * kThrough;
                        }
                    }
                    for (const auto& [across, upward, depth] : slopes) {
                        const int outer = outermost(0, across - at[0], upward - at[1]);
                        if (outer >= 0 && outer + at[2] < depth + kAhead) shown += kBuried;
                    }
                    if (shown < best.shown) best = {at, shown};
                }
            }
            return best;
        }

        std::vector<Spot> Hill(const std::vector<Spot>& hard, const Spot& most, int top) {
            std::vector<Spot> hill;
            for (const Spot& spot : hard) {
                if (spot[1] >= top + kMound) continue;
                for (int near = 0; near < 27; ++near) {
                    const Spot at{spot[0] + near % 3 - 1, spot[1] + near / 3 % 3 - 1, spot[2] + near / 9 - 1};
                    if (at[0] >= 0 && at[1] >= 0 && at[2] >= 0 && at[0] < most[0] && at[1] < most[1] && at[2] < most[2]) hill.push_back(at);
                }
            }
            return hill;
        }

        void AddIsland(Blocks& whole, int top, const std::vector<Spot>& hill) {
            const float wide = static_cast<float>(whole.size.width) * 0.5f;
            const float deep = static_cast<float>(whole.size.depth) * 0.5f;
            for (int y = 0; y < top; ++y) {
                const float down = static_cast<float>(top - 1 - y) / static_cast<float>(top);
                const float round = std::sqrt(1.0f - down * down);
                for (int z = 0; z < whole.size.depth; ++z) {
                    for (int x = 0; x < whole.size.width; ++x) {
                        const float across = (static_cast<float>(x) + 0.5f - wide) / wide;
                        const float ahead = (static_cast<float>(z) + 0.5f - deep) / deep;
                        const float turn = std::atan2(ahead, across);
                        const float rough = 0.92f + 0.05f * std::sin(turn * 5.0f + static_cast<float>(y) * 0.7f) + 0.03f * std::sin(turn * 9.0f - static_cast<float>(y) * 1.1f);
                        if (std::hypot(across, ahead) < round * rough) whole.Fill(x, y, z);
                    }
                }
            }
            for (const Spot& spot : hill) whole.Fill(spot[0], spot[1], spot[2]);
        }
    }

    Vector3 Frame::Toward(const Cell& axis) const {
        return step[0] * static_cast<float>(axis.x) + step[1] * static_cast<float>(axis.y) + step[2] * static_cast<float>(axis.z);
    }

    Cell Frame::Near(Vector3 point) const {
        const Vector3 away = point - origin;
        const auto along = [&](const Vector3& axis) { return static_cast<int>(std::lround(Vector3::Dot(away, axis) / axis.sqrMagnitude())); };
        return {along(step[0]), along(step[1]), along(step[2])};
    }

    float Frame::Block() const { return step[0].magnitude(); }

    std::optional<Cell> Frame::Piece(const Frame& other) const {
        const Vector3 away = other.origin - origin;
        std::array<int, 3> place{};
        for (int axis = 0; axis < 3; ++axis) {
            const float length = step[axis].magnitude();
            if ((other.step[axis] - step[axis]).magnitude() > length * kSlack) return std::nullopt;
            const float along = Vector3::Dot(away, step[axis]) / (length * length) / static_cast<float>(Grid::kPitch);
            place[axis] = static_cast<int>(std::lround(along));
            if (std::fabs(along - static_cast<float>(place[axis])) > kSlack) return std::nullopt;
        }
        return Cell{place[0], place[1], place[2]};
    }

    std::vector<int> Connected(const std::vector<std::optional<Cell>>& places, int start) {
        std::vector<int> joined{start};
        std::vector<Cell> taken{*places[start]};
        for (std::size_t next = 0; next < joined.size(); ++next) {
            for (std::size_t i = 0; i < places.size(); ++i) {
                if (!places[i] || std::find(taken.begin(), taken.end(), *places[i]) != taken.end()) continue;
                const Cell away = *places[i] - taken[next];
                if (std::abs(away.x) + std::abs(away.y) + std::abs(away.z) != 1) continue;
                joined.push_back(static_cast<int>(i));
                taken.push_back(*places[i]);
            }
        }
        return joined;
    }

    Grid::Grid(const std::vector<Cell>& places) {
        if (places.empty()) return;
        Cell high = places.front();
        low = high;
        for (const Cell& place : places) {
            low = {std::min(low.x, place.x), std::min(low.y, place.y), std::min(low.z, place.z)};
            high = {std::max(high.x, place.x), std::max(high.y, place.y), std::max(high.z, place.z)};
        }
        pieces = high - low + Cell{1, 1, 1};
        size = pieces * kPitch + Cell{1, 1, 1};
        lookup.assign(static_cast<std::size_t>(pieces.x) * pieces.y * pieces.z, -1);
        for (std::size_t i = 0; i < places.size(); ++i) {
            const Cell place = places[i] - low;
            lookup[(place.z * pieces.y + place.y) * pieces.x + place.x] = static_cast<int>(i);
            corners.push_back(place * kPitch);
        }
    }

    Grid::Copies Grid::Of(const Cell& cell) const {
        Copies copies;
        if (!Inside(cell)) return copies;
        const Cell piece{cell.x / kPitch, cell.y / kPitch, cell.z / kPitch};
        const Cell voxel{cell.x % kPitch, cell.y % kPitch, cell.z % kPitch};
        for (int corner = 0; corner < 8; ++corner) {
            const Cell back{corner & 1, corner >> 1 & 1, corner >> 2};
            if ((back.x && voxel.x) || (back.y && voxel.y) || (back.z && voxel.z)) continue;
            const Cell place = piece - back;
            if (place.x < 0 || place.y < 0 || place.z < 0 || place.x >= pieces.x || place.y >= pieces.y || place.z >= pieces.z) continue;
            const int found = lookup[(place.z * pieces.y + place.y) * pieces.x + place.x];
            if (found >= 0) copies.list[copies.count++] = {found, voxel + back * kPitch};
        }
        return copies;
    }

    Facing Face(const Frame& frame, Vector3 toViewer, Vector3 normal, Surface& surface) {
        Facing facing;
        facing.up = Closest(frame, Vector3(0.0f, 1.0f, 0.0f), {});
        const Vector3 up = frame.Toward(facing.up) / frame.Block();
        if (surface != Surface::Free) {
            const float slope = Vector3::Dot(normal, up);
            surface = slope > 0.7f ? Surface::Floor : slope < -0.7f ? Surface::Ceiling : Surface::Wall;
        }
        facing.front = Closest(frame, surface == Surface::Wall ? normal : toViewer, facing.up);
        facing.right = facing.front.Cross(facing.up);
        return facing;
    }

    Room Reach(const Grid& grid, const Facing& facing) {
        const auto length = [&](const Cell& axis) {
            const Span span = Along(grid, axis);
            return span.high - span.low + 1;
        };
        return {length(facing.right), length(facing.up), length(facing.front)};
    }

    Box Place(const Grid& grid, const Facing& facing, Room size, const Cell& hit, Surface surface) {
        int right = hit.Along(facing.right) - size.width / 2;
        int up = hit.Along(facing.up) - size.height / 2;
        int front = hit.Along(facing.front) - size.depth / 2;
        if (surface == Surface::Floor) up = hit.Along(facing.up) - 1;
        else if (surface == Surface::Ceiling) up = hit.Along(facing.up) - size.height + 2;
        else if (surface == Surface::Wall) front = hit.Along(facing.front) - 1;
        const Cell corner = facing.right * Fit(right, size.width, Along(grid, facing.right)) + facing.up * Fit(up, size.height, Along(grid, facing.up)) +
                            facing.front * Fit(front, size.depth, Along(grid, facing.front));
        return {corner, facing, size};
    }

    std::vector<Cell> Filled(const Grid& grid, const Frame& frame, Vector3 middle, Vector3 half) {
        constexpr float kLumpy = 1.1f;
        const float edge = frame.Block() * 0.5f;
        const auto part = [&](float away, float length) { return away / (length * kLumpy + edge); };
        std::vector<Cell> cells;
        for (int index = 0; index < grid.Count(); ++index) {
            const Vector3 away = frame.At(grid.At(index)) - middle;
            const Vector3 inside(part(away.x, half.x), part(away.y, half.y), part(away.z, half.z));
            if (inside.sqrMagnitude() < 1.0f) cells.push_back(grid.At(index));
        }
        return cells;
    }

    Statue Stand(const Grid& grid, const Facing& facing, const Blocks& shape, const std::vector<Cell>& core, bool island) {
        const Cell corner = facing.right * Along(grid, facing.right).low + facing.up * Along(grid, facing.up).low + facing.front * Along(grid, facing.front).low;
        Statue statue{Blocks(Reach(grid, facing)), {corner, facing, Reach(grid, facing)}};
        std::vector<Spot> hard;
        for (const Cell& cell : core) {
            const Cell away = cell - corner;
            hard.push_back({away.Along(facing.right), away.Along(facing.up), away.Along(facing.front)});
        }
        const Spot most{statue.blocks.size.width, statue.blocks.size.height, statue.blocks.size.depth};
        const Spot size{shape.size.width, shape.size.height, shape.size.depth};
        std::vector<Spot> filled;
        for (int index = 0; index < static_cast<int>(shape.filled.size()); ++index) {
            if (shape.filled[index]) filled.push_back({index % size[0], index / size[0] % size[1], index / size[0] / size[1]});
        }
        std::vector<std::vector<int>> cover;
        for (const Side& side : kSides) cover.push_back(Outline(filled, size, side));
        Choice choice = Hide(most, size, cover, hard, {}, 0);
        const int above = most[1] - size[1];
        if (island && above >= kIsland) {
            std::vector<Spot> open;
            std::copy_if(hard.begin(), hard.end(), std::back_inserter(open), [&](const Spot& spot) { return spot[1] >= above + kMound; });
            const std::vector<Spot> hill = Hill(hard, most, above);
            const Choice top = Hide(most, size, cover, open, hill, above);
            if (top.shown + kIslandCost < choice.shown) {
                choice = top;
                AddIsland(statue.blocks, above, hill);
            }
        }
        for (const Spot& spot : filled) statue.blocks.Fill(choice.at[0] + spot[0], choice.at[1] + spot[1], choice.at[2] + spot[2]);
        return statue;
    }

    std::vector<std::uint8_t> Carve(const Grid& grid, const Blocks& blocks, const Box& box, Surface surface, Clear clear) {
        std::vector<std::uint8_t> want(grid.Count(), clear == Clear::Everything ? kAir : kKeep);
        if (clear == Clear::Around) {
            const int down = surface == Surface::Floor ? 1 : -1;
            const int top = box.size.height + (surface == Surface::Ceiling ? -1 : 1);
            const int back = surface == Surface::Wall ? 1 : -1;
            for (int z = back; z <= box.size.depth; ++z) {
                for (int y = down; y < top; ++y) {
                    for (int x = -1; x <= box.size.width; ++x) {
                        const Cell cell = box.At(x, y, z);
                        if (grid.Inside(cell)) want[grid.Index(cell)] = kAir;
                    }
                }
            }
        }
        for (int z = 0; z < blocks.size.depth; ++z) {
            for (int y = 0; y < blocks.size.height; ++y) {
                for (int x = 0; x < blocks.size.width; ++x) {
                    if (!blocks.At(x, y, z)) continue;
                    const Cell cell = box.At(x, y, z);
                    if (grid.Inside(cell)) want[grid.Index(cell)] = kRock;
                }
            }
        }
        return want;
    }

    Job::Job(const Grid& grid, std::vector<std::uint8_t> want, const Cell& onward) : grid(grid), want(std::move(want)), onward(onward) {}

    void Job::Check(const std::vector<std::uint8_t>& rock) {
        pending.clear();
        for (int index = 0; index < grid.Count(); ++index) {
            if (want[index] == kKeep || rock[index] == want[index] || rock[index] == kKeep) continue;
            pending.push_back(index);
        }
        std::sort(pending.begin(), pending.end(), [&](int left, int right) {
            const int first = grid.At(left).Along(onward);
            const int second = grid.At(right).Along(onward);
            return first != second ? first < second : left < right;
        });
    }

    std::vector<Change> Job::Next(std::vector<int> room, int most, int ahead, const std::function<bool(const Cell&)>& busy) {
        std::vector<Change> changes;
        std::size_t kept = 0;
        std::size_t next = 0;
        bool started = false;
        int first = 0;
        for (; next < pending.size() && static_cast<int>(changes.size()) < most; ++next) {
            const Cell cell = grid.At(pending[next]);
            if (busy(cell)) {
                pending[kept++] = pending[next];
                continue;
            }
            const int layer = cell.Along(onward);
            if (!started) first = layer;
            started = true;
            if (layer > first + ahead) break;
            const Grid::Copies copies = grid.Of(cell);
            const bool fits = static_cast<int>(changes.size()) + copies.count <= most && std::all_of(copies.begin(), copies.end(), [&](const Grid::Copy& copy) { return room[copy.piece] > 0; });
            if (!fits) {
                pending[kept++] = pending[next];
                continue;
            }
            for (const auto& [piece, voxel] : copies) {
                --room[piece];
                changes.push_back({piece, voxel, want[pending[next]] == kRock});
            }
        }
        for (; next < pending.size(); ++next) pending[kept++] = pending[next];
        pending.resize(kept);
        return changes;
    }

    bool Job::Held(const std::function<bool(const Cell&)>& busy) const {
        return std::all_of(pending.begin(), pending.end(), [&](int index) { return busy(grid.At(index)); });
    }

    std::vector<std::uint8_t> Restore(const std::vector<std::uint8_t>& want, const std::vector<std::uint8_t>& before) {
        std::vector<std::uint8_t> back(want.size(), kKeep);
        for (std::size_t i = 0; i < want.size(); ++i) {
            if (want[i] != kKeep) back[i] = before[i] == kMixed ? static_cast<std::uint8_t>(kAir) : before[i];
        }
        return back;
    }

    double Duration(const Grid& grid, Job job, int most, int ahead, double gap) {
        const std::vector<int> room(grid.Pieces(), Job::kMostWaiting);
        double time = 0.0;
        while (job.Left() > 0) {
            int sent = 0;
            std::vector<int> left = room;
            while (sent < most) {
                const std::vector<Change> changes = job.Next(left, most - sent, ahead, [](const Cell&) { return false; });
                if (changes.empty()) break;
                for (const Change& change : changes) --left[change.piece];
                sent += static_cast<int>(changes.size());
            }
            if (sent == 0) break;
            time += gap;
        }
        return time;
    }
}
