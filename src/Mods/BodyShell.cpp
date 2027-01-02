#include "BodyKit.hpp"

namespace BloodedVR::CarBody {
    namespace {
        constexpr float kShoulder = 0.945f;
        constexpr float kLip = 0.045f;

        float Waist(float up) {
            if (up < 0.35f) return 0.93f + 0.065f * Soft(0.0f, 0.35f, up);
            if (up < 0.62f) return 0.995f + 0.005f * Soft(0.35f, 0.62f, up);
            const float over = (up - 0.62f) / 0.38f;
            return 1.0f - (1.0f - kShoulder) * over * over;
        }

        float Hump(float z, float centre, float half) {
            const float share = (z - centre) / half;
            return std::exp(-share * share);
        }
    }

    Coach::Coach(int kind, const Colour& accent, const Fit& fit) : kind(kind), accent(accent), fit(fit) {
        const Cabin cabin(kind, accent, fit);
        skin = cabin.Looks();
        room = cabin.Space();
        lines = LinesOf(kind);
        ground = -fit.floor - Under(kind);
        sill = ground + 0.15f;
        middle = (room.left + room.right) * 0.5f;
        wide = (room.right - room.left) * 0.5f + 0.095f;
        const float tall = std::clamp(-ground / 1.0f, 0.82f, 1.15f);
        lines.radius *= tall;
        arch = lines.radius + kLip;
        deckAt = room.back - 0.42f;
        body.outside = tyre.outside = true;
        body.heart = {middle, -0.62f, 0.2f};
        tyre.heart = {};
        body.change = [this](Vec& at, Colour& colour) {
            const float low = 0.62f + 0.38f * Soft(ground, ground + 0.36f, at.y);
            for (int i = 0; i < 3; ++i) colour[i] *= low;
            at = Cabin::Bend(Warp(at), this->fit);
        };
    }

    std::vector<float> Coach::Steps(float from, float to, int count) {
        std::vector<float> steps;
        for (int i = 0; i <= count; ++i) steps.push_back(from + (to - from) * static_cast<float>(i) / static_cast<float>(count));
        return steps;
    }

    Vec Coach::Warp(Vec at) const {
        if (kind >= Plane || kind == Bike || kind == Chopper) return at;
        const float share = std::min(std::fabs(at.x - middle) / wide, 1.1f);
        const float curve = share * share * std::sqrt(share);
        at.z -= lines.round * curve * Soft(lines.front + arch * 0.6f, lines.nose, at.z);
        at.z += std::min(lines.round, 0.22f) * 0.8f * curve * Soft(lines.rear - arch * 0.6f, lines.tail, at.z);
        return at;
    }

    float Coach::Half(float z) const {
        const float waist = kind == Truck ? 0.0f : 0.016f * Hump(z, 0.1f, 0.6f);
        return wide - waist - 0.03f * Soft(lines.front, lines.nose, z) - 0.03f * Soft(lines.rear, lines.tail, z);
    }

    float Coach::Crest(float z) const {
        const float cowl = room.dash - 0.022f;
        if (z >= room.cowl) {
            const float share = std::clamp((z - room.cowl) / (lines.nose - room.cowl), 0.0f, 1.0f);
            return cowl - lines.hood * (0.3f * share + 0.7f * share * share);
        }
        if (z <= deckAt) return room.belt + 0.022f + lines.deck * Soft(deckAt, lines.tail, z);
        return room.belt + 0.022f;
    }

    float Coach::Shoulder(float z) const {
        const float fenders = lines.fender * (Hump(z, lines.front, 0.34f) + Hump(z, lines.rear, 0.36f));
        if (z >= room.cowl) return room.belt - 0.012f - (Crest(room.cowl) - Crest(z)) * 0.94f + fenders;
        return std::min(room.belt - 0.012f, Crest(z) - 0.02f) + fenders;
    }

    float Coach::Bottom(float z) const {
        float low = sill + 0.05f * Soft(lines.front + arch, lines.nose, z) + 0.07f * Soft(lines.rear - arch, lines.tail, z);
        for (const float axle : {lines.front, lines.rear}) {
            const float off = z - axle;
            if (std::fabs(off) < arch) low = std::max(low, ground + lines.radius + std::sqrt(arch * arch - off * off));
        }
        return low;
    }

    float Coach::Side(float y, float z) const {
        const float up = std::clamp((y - sill) / (Shoulder(z) - sill), 0.0f, 1.0f);
        float out = Half(z) * Waist(up);
        for (const float axle : {lines.front, lines.rear}) {
            const float away = std::hypot(z - axle, y - ground - lines.radius) - arch;
            out += lines.flare * Soft(0.15f, 0.0f, away) * (axle == lines.rear ? 1.15f : 1.0f);
        }
        return out;
    }

    float Coach::Edge(float z) const { return Side(Shoulder(z), z); }

    float Coach::Top(float x, float z) const {
        const float share = std::min(std::fabs(x - middle) / Edge(z), 1.0f);
        const float edge = share * share * share;
        float y = Crest(z) + (Shoulder(z) - Crest(z)) * edge;
        y += lines.scoop * Bump(x, middle, 0.2f) * Soft(1.16f, 1.24f, z) * Soft(lines.nose - 0.3f, lines.nose - 0.75f, z);
        if (z > room.cowl && kind != Truck) y += 0.012f * (Hump(x, middle - wide * 0.5f, 0.05f) + Hump(x, middle + wide * 0.5f, 0.05f)) * Soft(lines.nose, lines.nose - 0.5f, z);
        return y;
    }

    Vec Coach::Ahead(float x, float down) const {
        const float z = lines.nose;
        const float share = std::clamp((x - middle) / Edge(z), -1.0f, 1.0f);
        const float top = Top(x, z);
        const float y = top + (Bottom(z) - top) * down;
        const float out = Side(y, z) / Edge(z);
        const float belly = 0.075f * std::sin(std::pow(down, 0.7f) * kPi * 0.82f) * (1.0f - share * share * share * share);
        return {middle + (x - middle) * out, y, z + belly};
    }

    Vec Coach::Behind(float x, float down) const {
        const float z = lines.tail;
        const float share = std::clamp((x - middle) / Edge(z), -1.0f, 1.0f);
        const float top = Top(x, z);
        const float y = top + (Bottom(z) - top) * down;
        const float out = Side(y, z) / Edge(z);
        const float belly = (0.05f * std::sin(down * kPi) + 0.035f * Soft(0.5f, 0.62f, down) * Soft(1.05f, 0.9f, down)) * (1.0f - share * share * share * share);
        return {middle + (x - middle) * out, y, z - belly};
    }

    std::vector<float> Coach::Stations(float from, float to) const {
        std::vector<float> all;
        for (float z = from; z < to; z += 0.11f) all.push_back(z);
        all.push_back(to);
        for (const float axle : {lines.front, lines.rear}) {
            for (int i = 0; i <= 18; ++i) all.push_back(axle + std::cos(kPi * static_cast<float>(i) / 18.0f) * arch);
            for (const float off : {-1.0f, 1.0f}) all.push_back(axle + off * (arch + 0.004f));
        }
        std::sort(all.begin(), all.end());
        std::vector<float> kept;
        for (const float z : all) if (z >= from - 1.0e-4f && z <= to + 1.0e-4f && (kept.empty() || z - kept.back() > 0.0035f)) kept.push_back(z);
        kept.back() = to;
        return kept;
    }

    void Coach::Patch(int columns, int rows, const Finish& finish, const Point& at) {
        body.frame = {};
        std::vector<Clay::Row> made;
        for (const float down : Steps(0.0f, 1.0f, rows)) {
            Clay::Row row;
            for (const float along : Steps(0.0f, 1.0f, columns)) row.push_back(at(along, down));
            made.push_back(row);
        }
        body.Loft(made, finish);
    }

    void Coach::Pane(int columns, int rows, const Colour& tint, const Point& at) {
        const Pack::Font& font = Pack::LoadFont();
        for (int row = 0; row < rows; ++row) {
            for (int i = 0; i < columns; ++i) {
                const int first = static_cast<int>(windows.positions.size() / 3);
                for (const auto& [k, r] : {std::pair{i, row}, std::pair{i + 1, row}, std::pair{i + 1, row + 1}, std::pair{i, row + 1}}) {
                    const float along = static_cast<float>(k) / static_cast<float>(columns);
                    const float down = static_cast<float>(r) / static_cast<float>(rows);
                    const Vec place = Cabin::Bend(Warp(at(along, down)), fit);
                    const float glint = 0.16f * Soft(0.55f, 0.0f, down) + 0.05f * std::sin(along * 9.0f + down * 4.0f);
                    windows.positions.insert(windows.positions.end(), {place.x, place.y, place.z});
                    windows.uvs.insert(windows.uvs.end(), {font.white[0], font.white[1]});
                    windows.colours.insert(windows.colours.end(), {tint[0] + glint, tint[1] + glint, tint[2] + glint * 1.15f, tint[3]});
                }
                windows.triangles.insert(windows.triangles.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
            }
        }
    }

    void Coach::Mark(const Frame& plane, const std::function<void(Painter&)>& draw) { Cabin::Paint(marks, plane, fit, draw); }

    void Coach::Flanks() {
        const std::vector<float> ups{0.0f, 0.1f, 0.22f, 0.36f, 0.5f, 0.64f, 0.78f, 0.9f, 1.0f};
        const std::vector<float> along = Stations(lines.tail, lines.nose);
        for (const float side : {-1.0f, 1.0f}) {
            std::vector<Clay::Row> rows;
            for (const float z : along) {
                Clay::Row row;
                const float low = Bottom(z);
                const float high = Shoulder(z);
                for (const float up : ups) {
                    const float y = low + (high - low) * up;
                    row.push_back({middle + side * Side(y, z), y, z});
                }
                rows.push_back(row);
            }
            body.frame = {};
            body.Loft(rows, skin.paint);
            const float inner = side < 0.0f ? room.left : room.right;
            std::vector<Clay::Row> ledge;
            for (const float z : Steps(deckAt, room.cowl, 14)) {
                const float edge = middle + side * Side(Shoulder(z), z);
                ledge.push_back({{edge, Shoulder(z), z}, {edge - side * 0.02f, room.belt + 0.004f, z}, {inner - side * 0.005f, room.belt + 0.006f, z}});
            }
            body.Loft(ledge, skin.paint);
            std::vector<Clay::Row> skirt;
            const bool rugged = kind == Truck || kind == Rally;
            for (const float z : Steps(lines.rear + arch + 0.03f, lines.front - arch - 0.03f, 10)) {
                const float edge = Side(sill, z);
                skirt.push_back({{middle + side * (edge + 0.004f), sill + 0.022f, z}, {middle + side * (edge + (rugged ? 0.05f : 0.026f)), sill - 0.016f, z}, {middle + side * (edge - 0.03f), sill - 0.062f, z}});
            }
            body.Loft(skirt, kind == Race || kind == Super ? kCarbonLight : kPlastic);
            for (const float axle : {lines.front, lines.rear}) {
                Clay::Row lip;
                for (const float turn : Steps(0.04f, 0.96f, 20)) {
                    const float z = axle + std::cos(turn * kPi) * arch;
                    const float y = ground + lines.radius + std::sin(turn * kPi) * arch;
                    if (y > sill - 0.01f) lip.push_back({middle + side * (Side(y, z) - 0.004f), y, z});
                }
                body.Tube(lip, kind == Truck || kind == Rally ? 0.02f : 0.011f, 8, kind == Truck || kind == Rally ? kPlastic : skin.paint);
            }
        }
    }

    void Coach::Lids() {
        const auto lid = [&](float from, float to, int count) {
            std::vector<Clay::Row> rows;
            for (const float z : Steps(from, to, count)) {
                Clay::Row row;
                for (const float share : Steps(-1.0f, 1.0f, 32)) row.push_back({middle + share * Edge(z), Top(middle + share * Edge(z), z), z});
                rows.push_back(row);
            }
            body.frame = {};
            body.Loft(rows, skin.paint);
        };
        lid(room.cowl + 0.012f, lines.nose, 20);
        if (!lines.bed) lid(lines.tail, deckAt, 9);
    }

    void Coach::Faces() {
        for (const bool front : {true, false}) {
            std::vector<Clay::Row> rows;
            for (const float down : Steps(0.0f, 1.0f, 16)) {
                Clay::Row row;
                for (const float share : Steps(-1.0f, 1.0f, 32)) {
                    const float x = middle + share * Edge(front ? lines.nose : lines.tail);
                    row.push_back(front ? Ahead(x, down) : Behind(x, down));
                }
                rows.push_back(row);
            }
            body.frame = {};
            body.Loft(rows, skin.paint);
        }
    }

    void Coach::Belly() {
        body.frame = {};
        const float high = -0.36f;
        const float low = ground + 0.11f;
        const auto block = [&](float from, float to, float half) { body.Block({middle, (low + high) * 0.5f, (from + to) * 0.5f}, {half, (high - low) * 0.5f, std::fabs(to - from) * 0.5f}, 0.01f, kHole); };
        block(room.cowl + 0.08f, lines.nose - 0.16f, wide - 0.34f);
        block(lines.tail + 0.16f, room.back - 0.18f, wide - 0.34f);
        body.Block({middle, sill - 0.045f, (lines.front + lines.rear) * 0.5f}, {wide - 0.1f, 0.012f, (lines.front - lines.rear) * 0.5f - arch}, 0.006f, kHole);
    }

    void Coach::Wells() {
        for (const float side : {-1.0f, 1.0f}) {
            for (const float axle : {lines.front, lines.rear}) {
                std::vector<Clay::Row> well;
                for (const float turn : Steps(-0.08f, 1.08f, 18)) {
                    const float z = axle + std::cos(turn * kPi) * arch;
                    const float y = ground + lines.radius + std::sin(turn * kPi) * arch;
                    const float edge = Side(std::max(y, sill), z) - 0.006f;
                    well.push_back({{middle + side * edge, y, z}, {middle + side * (wide - 0.36f), y, z}});
                }
                body.frame = {};
                body.Loft(well, kHole);
                hubs.push_back({{middle + side * (wide - lines.tyre * 0.5f - 0.02f + lines.flare * 0.8f), ground + lines.radius, axle}, lines.radius, axle == lines.front, side < 0.0f});
            }
        }
    }

    void Coach::House() {
        const float top = room.roof;
        const Finish dark{{0.04f, 0.04f, 0.045f, 1.0f}, 0.6f, 12.0f};
        for (const float side : {room.left, room.right}) {
            const float in = side < 0.0f ? 1.0f : -1.0f;
            const Clay::Row line = Curve({{side - in * 0.022f, room.dash - 0.045f, room.cowl + 0.004f}, {side + in * 0.016f, Between({0, room.dash, 0}, {0, top, 0}, 0.55f).y + 0.012f, room.header + (room.cowl - room.header) * 0.44f + 0.01f},
                                          {side + in * 0.055f, top + 0.004f, room.header + 0.012f}, {side + in * 0.06f, top + 0.024f, 0.0f}, {side + in * 0.055f, top + 0.0f, -0.46f}, {side + in * 0.006f, room.belt + 0.01f, deckAt - 0.01f}}, 8);
            body.frame = {};
            body.Tube(line, 0.033f, 12, skin.paint);
            body.Tube({{side - in * 0.004f, room.belt - 0.01f, -0.36f}, {side + in * 0.058f, top + 0.012f, -0.33f}}, 0.034f, 10, dark);
        }
        const float left = room.left + 0.045f;
        const float right = room.right - 0.045f;
        Patch(18, 14, kind == Electric || kind == Super ? dark : skin.paint, [&](float along, float down) {
            const float x = left + (right - left) * along;
            const float share = along * 2.0f - 1.0f;
            const float z = room.header + 0.035f - (room.header + 0.035f + 0.69f) * down;
            const float fall = 0.05f * Soft(0.0f, -0.69f, z) + 0.022f * Soft(room.header - 0.1f, room.header + 0.04f, z);
            return Vec{x, top + 0.052f + 0.034f * (1.0f - share * share) - fall, z};
        });
        if (lines.bed) {
            Patch(16, 6, skin.paint, [&](float along, float down) {
                const float y = room.belt + 0.02f - (room.belt + 0.02f - sill) * down;
                return Vec{middle + (along * 2.0f - 1.0f) * Side(y, deckAt), y, deckAt - 0.02f};
            });
        }
    }

    void Coach::Windows() {
        const Colour tint{0.06f, 0.08f, 0.1f, 0.6f};
        const float top = room.roof;
        Pane(14, 7, tint, [&](float along, float down) {
            const float share = along * 2.0f - 1.0f;
            const float half = (room.right - room.left) * 0.5f - 0.055f * (1.0f - down);
            return Vec{middle + share * half, top + 0.02f + (room.dash - 0.05f - top - 0.02f) * down, room.header + 0.02f + (room.cowl - room.header) * down + 0.035f * (1.0f - share * share)};
        });
        for (const float side : {room.left, room.right}) {
            const float in = side < 0.0f ? 1.0f : -1.0f;
            const Clay::Row rail = Curve({{side - in * 0.01f, room.dash - 0.045f, room.cowl - 0.02f}, {side + in * 0.022f, Between({0, room.dash, 0}, {0, top, 0}, 0.55f).y, room.header + (room.cowl - room.header) * 0.44f},
                                          {side + in * 0.062f, top - 0.005f, room.header}, {side + in * 0.067f, top + 0.015f, 0.0f}, {side + in * 0.062f, top, -0.45f}, {side + in * 0.014f, room.belt + 0.01f, deckAt}}, 6);
            const int last = static_cast<int>(rail.size()) - 1;
            Pane(last, 4, tint, [&](float along, float down) {
                const Vec high = rail[static_cast<std::size_t>(std::lround(along * static_cast<float>(last)))];
                return Between(high, {side - in * 0.004f, room.belt, high.z}, down);
            });
        }
        Pane(12, 5, tint, [&](float along, float down) {
            const float share = along * 2.0f - 1.0f;
            const float half = (room.right - room.left) * 0.5f - 0.07f + 0.05f * down;
            return Vec{middle + share * half, top - 0.006f + (room.belt + 0.02f - top) * down, -0.68f + (deckAt + 0.68f) * down - 0.03f * (1.0f - share * share)};
        });
    }

    void Coach::Auto() {
        Flanks();
        Lids();
        Faces();
        Belly();
        Wells();
        House();
        Windows();
        if (lines.bed) Bed();
        Lamps();
        Rear();
        Trims();
        Spoiler();
        const Finish dark{{0.1f, 0.1f, 0.11f, 1.0f}, 0.5f, 12.0f};
        const Finish silver{{0.62f, 0.63f, 0.67f, 1.0f}, 0.6f, 12.0f};
        const Finish gold{{0.72f, 0.52f, 0.2f, 1.0f}, 0.5f, 12.0f};
        switch (kind) {
            case Tuner: Wheel(lines.radius, lines.tyre, {Canvas::Mix(accent, kWhite, 0.25f), 0.5f, 12.0f}, 6); break;
            case Sport: Wheel(lines.radius, lines.tyre, silver, 10); break;
            case Muscle: Wheel(lines.radius, lines.tyre, kChrome, 5); break;
            case Super: Wheel(lines.radius, lines.tyre, dark, 7); break;
            case Race: Wheel(lines.radius, lines.tyre, dark, 12); break;
            case Rally: Wheel(lines.radius, lines.tyre, gold, 8); break;
            case Truck: Wheel(lines.radius, lines.tyre, kChrome, 6); break;
            default: Wheel(lines.radius, lines.tyre, {{0.8f, 0.81f, 0.84f, 1.0f}, 0.4f, 12.0f}, 4); break;
        }
    }

    Outside Coach::Finished() {
        Outside made;
        body.Pour(made.body, true);
        tyre.Pour(made.wheel);
        made.marks = std::move(marks);
        made.windows = std::move(windows);
        for (Hub& hub : hubs) {
            const Vec at = Cabin::Bend({hub.at[0], hub.at[1], hub.at[2]}, fit);
            hub.at = {at.x, at.y, at.z};
        }
        made.hubs = std::move(hubs);
        made.legs = legs;
        return made;
    }
}
