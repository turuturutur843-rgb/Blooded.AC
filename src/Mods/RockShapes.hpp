#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::Rock {
    struct Room {
        int width = 0;
        int height = 0;
        int depth = 0;

        bool operator==(const Room&) const = default;
    };

    struct Blocks {
        Room size;
        std::vector<std::uint8_t> filled;

        Blocks() = default;
        explicit Blocks(Room size) : size(size), filled(static_cast<std::size_t>(size.width) * size.height * size.depth, 0) {}

        bool Inside(int x, int y, int z) const { return x >= 0 && y >= 0 && z >= 0 && x < size.width && y < size.height && z < size.depth; }
        std::size_t Index(int x, int y, int z) const { return (static_cast<std::size_t>(z) * size.height + y) * size.width + x; }
        bool At(int x, int y, int z) const { return Inside(x, y, z) && filled[Index(x, y, z)] != 0; }
        void Fill(int x, int y, int z) { if (Inside(x, y, z)) filled[Index(x, y, z)] = 1; }
        int Count() const;
        bool Shows() const;
        Blocks Turned(int quarters) const;
    };

    struct Model {
        std::vector<std::array<float, 3>> points;
        std::vector<std::array<int, 3>> faces;
    };

    std::optional<Model> ReadObj(const std::string& text);
    std::optional<Model> ReadStl(const std::string& data);
    Blocks FromModel(const Model& model, Room room);
    const std::vector<std::string>& ShapeNames();
    Blocks FromShape(const std::string& name, Room room);
    Blocks FromText(const std::string& text, Room room, int thickness, bool* cut = nullptr);
}
