#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <vector>

namespace BloodedVR {
    class VoiceCleaner {
    public:
        struct Tune {
            float floor = 0.1f;
            float strength = 1.0f;
            bool level = true;
        };

        explicit VoiceCleaner(int rate);

        int Rate() const { return rate; }
        int Delay() const { return size; }
        bool Speaking() const { return speaking > 0.5f; }
        float Run(float value, const Tune& tune);

    private:
        static constexpr int kParts = 8;

        void Transform();
        void Learn();
        void Remember(bool sound);
        void Listen();
        void Level(const Tune& tune);
        void Frame(const Tune& tune);

        int rate;
        int size;
        int hop;
        int bins;
        int at = 0;
        int frames = 0;
        int heard = 0;
        int part = 0;
        int partFrames;
        float scale;
        float step;
        float settle;
        float fresh;
        float silent = 0.0f;
        float hold = 0.0f;
        float speaking = 0.0f;
        float loud = 0.0f;
        float wanted = 1.0f;
        float gain = 1.0f;
        float peak = 0.0f;
        float follow;
        float relax;
        std::vector<float> window;
        std::vector<float> input;
        std::vector<float> output;
        std::vector<float> tone;
        std::vector<float> power;
        std::vector<float> smooth;
        std::vector<float> noise;
        std::vector<float> before;
        std::vector<float> keep;
        std::vector<float> past;
        std::array<std::vector<float>, kParts> lowest;
        std::vector<int> order;
        std::vector<std::complex<float>> turns;
        std::vector<std::complex<float>> work;
    };
}
