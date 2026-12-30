#include "Sha256.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace BloodedVR {
    namespace {
        constexpr std::array<std::uint32_t, 64> kRounds{
                0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
                0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
                0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
                0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
        };
    }

    void Sha256::Mix(const std::uint8_t* block) {
        std::array<std::uint32_t, 64> word{};
        for (std::size_t i = 0; i < 16; ++i) {
            word[i] = static_cast<std::uint32_t>(block[i * 4]) << 24 | static_cast<std::uint32_t>(block[i * 4 + 1]) << 16 | static_cast<std::uint32_t>(block[i * 4 + 2]) << 8 | block[i * 4 + 3];
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t low = std::rotr(word[i - 15], 7) ^ std::rotr(word[i - 15], 18) ^ word[i - 15] >> 3;
            const std::uint32_t high = std::rotr(word[i - 2], 17) ^ std::rotr(word[i - 2], 19) ^ word[i - 2] >> 10;
            word[i] = word[i - 16] + low + word[i - 7] + high;
        }
        auto [a, b, c, d, e, f, g, h] = state;
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t one = h + (std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25)) + ((e & f) ^ (~e & g)) + kRounds[i] + word[i];
            const std::uint32_t two = (std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g;
            g = f;
            f = e;
            e = d + one;
            d = c;
            c = b;
            b = a;
            a = one + two;
        }
        const std::array<std::uint32_t, 8> next{a, b, c, d, e, f, g, h};
        for (std::size_t i = 0; i < state.size(); ++i) state[i] += next[i];
    }

    void Sha256::Add(const void* data, std::size_t size) {
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        while (size > 0) {
            const std::size_t used = total % rest.size();
            const std::size_t part = std::min(size, rest.size() - used);
            std::memcpy(rest.data() + used, bytes, part);
            total += part;
            bytes += part;
            size -= part;
            if (used + part == rest.size()) Mix(rest.data());
        }
    }

    std::string Sha256::Finish() {
        const std::uint64_t bits = total * 8;
        const std::uint8_t end = 0x80;
        const std::uint8_t empty = 0;
        Add(&end, 1);
        while (total % rest.size() != 56) Add(&empty, 1);
        for (int shift = 56; shift >= 0; shift -= 8) {
            const auto byte = static_cast<std::uint8_t>(bits >> shift);
            Add(&byte, 1);
        }
        constexpr char digits[] = "0123456789abcdef";
        std::string text;
        for (const std::uint32_t part : state) {
            for (int shift = 28; shift >= 0; shift -= 4) text += digits[part >> shift & 0xF];
        }
        return text;
    }
}
