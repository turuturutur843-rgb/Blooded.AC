#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace BloodedVR::Song {
    inline constexpr int kThereminLow = 45;
    inline constexpr int kThereminHigh = 93;

    struct Note {
        double start = 0.0;
        double length = 0.0;
        int pitch = 60;
        float volume = 1.0f;
        bool lead = false;
    };

    struct Score {
        std::vector<Note> notes;
        double length = 0.0;
    };

    std::vector<std::string> BuiltIn();
    Score Compose(const std::string& name);
    Score ReadMidi(const std::vector<std::uint8_t>& data);
    std::vector<Note> LeadLine(const Score& score);
    void Thin(std::vector<Note>& chord, std::size_t most);

    std::vector<int> Ladder(int scale, int key, int octaves);
    std::vector<int> Chord(int root, int scale, int key);
    int Fold(int pitch, int low, int high);
    float Frequency(int pitch);
    std::string Name(int pitch);
}
