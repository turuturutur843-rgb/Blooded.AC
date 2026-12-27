#pragma once

#include "RockShapes.hpp"

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace BloodedVR::Rock {
    using BNM::Structures::Unity::Vector3;

    struct Cell {
        int x = 0;
        int y = 0;
        int z = 0;

        bool operator==(const Cell&) const = default;
        Cell operator+(const Cell& other) const { return {x + other.x, y + other.y, z + other.z}; }
        Cell operator-(const Cell& other) const { return {x - other.x, y - other.y, z - other.z}; }
        Cell operator*(int times) const { return {x * times, y * times, z * times}; }
        int Along(const Cell& axis) const { return x * axis.x + y * axis.y + z * axis.z; }
        Cell Cross(const Cell& other) const { return {y * other.z - z * other.y, z * other.x - x * other.z, x * other.y - y * other.x}; }
    };

    struct Frame {
        Vector3 origin;
        std::array<Vector3, 3> step;

        Vector3 Toward(const Cell& axis) const;
        Vector3 At(const Cell& cell) const { return origin + Toward(cell); }
        Cell Near(Vector3 point) const;
        float Block() const;
        std::optional<Cell> Piece(const Frame& other) const;
    };

    std::vector<int> Connected(const std::vector<std::optional<Cell>>& places, int start);

    class Grid {
    public:
        static constexpr int kChunk = 16;
        static constexpr int kPitch = kChunk - 1;

        struct Copy {
            int piece = 0;
            Cell voxel;
        };

        struct Copies {
            std::array<Copy, 8> list;
            int count = 0;

            const Copy* begin() const { return list.data(); }
            const Copy* end() const { return list.data() + count; }
        };

        Grid() = default;
        explicit Grid(const std::vector<Cell>& places);

        Cell Size() const { return size; }
        int Count() const { return size.x * size.y * size.z; }
        std::size_t Pieces() const { return corners.size(); }
        bool Inside(const Cell& cell) const { return cell.x >= 0 && cell.y >= 0 && cell.z >= 0 && cell.x < size.x && cell.y < size.y && cell.z < size.z; }
        int Index(const Cell& cell) const { return (cell.z * size.y + cell.y) * size.x + cell.x; }
        Cell At(int index) const { return {index % size.x, index / size.x % size.y, index / size.x / size.y}; }
        Cell First() const { return low * kPitch; }
        Cell At(const Copy& copy) const { return corners[copy.piece] + copy.voxel; }
        Copies Of(const Cell& cell) const;

    private:
        Cell low;
        Cell pieces;
        Cell size;
        std::vector<int> lookup;
        std::vector<Cell> corners;
    };

    struct Facing {
        Cell right{1, 0, 0};
        Cell up{0, 1, 0};
        Cell front{0, 0, -1};

        bool operator==(const Facing&) const = default;
    };

    struct Box {
        Cell corner;
        Facing facing;
        Room size;

        Cell At(int x, int y, int z) const { return corner + facing.right * x + facing.up * y + facing.front * z; }
    };

    struct Statue {
        Blocks blocks;
        Box box;
    };

    enum class Surface { Free, Floor, Wall, Ceiling };
    enum class Clear { Nothing, Around, Everything };
    enum Want : std::uint8_t { kKeep, kAir, kRock, kMixed };

    Facing Face(const Frame& frame, Vector3 toViewer, Vector3 normal, Surface& surface);
    Room Reach(const Grid& grid, const Facing& facing);
    Box Place(const Grid& grid, const Facing& facing, Room size, const Cell& hit, Surface surface);
    std::vector<Cell> Filled(const Grid& grid, const Frame& frame, Vector3 middle, Vector3 half);
    Statue Stand(const Grid& grid, const Facing& facing, const Blocks& shape, const std::vector<Cell>& core, bool island);
    std::vector<std::uint8_t> Carve(const Grid& grid, const Blocks& blocks, const Box& box, Surface surface, Clear clear);

    struct Change {
        int piece = 0;
        Cell voxel;
        bool solid = false;
    };

    class Job {
    public:
        static constexpr int kMostWaiting = 64;

        Job(const Grid& grid, std::vector<std::uint8_t> want, const Cell& onward);

        void Check(const std::vector<std::uint8_t>& rock);
        std::size_t Left() const { return pending.size(); }
        bool Held(const std::function<bool(const Cell&)>& busy) const;
        std::vector<Change> Next(std::vector<int> room, int most, int ahead, const std::function<bool(const Cell&)>& busy);

    private:
        Grid grid;
        std::vector<std::uint8_t> want;
        Cell onward;
        std::vector<int> pending;
    };

    std::vector<std::uint8_t> Restore(const std::vector<std::uint8_t>& want, const std::vector<std::uint8_t>& before);
    double Duration(const Grid& grid, Job job, int most, int ahead, double gap);
}
