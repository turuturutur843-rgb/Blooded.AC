#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace BloodedVR {
    class Sha256 {
    public:
        void Add(const void* data, std::size_t size);
        std::string Finish();

    private:
        void Mix(const std::uint8_t* block);

        std::array<std::uint32_t, 8> state{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        std::array<std::uint8_t, 64> rest{};
        std::uint64_t total = 0;
    };
}
