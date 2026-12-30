#pragma once

#include "Core.hpp"

#include <cstddef>
#include <deque>
#include <functional>
#include <utility>

namespace BloodedVR {
    class Turns {
    public:
        void Add(std::function<void()> play) {
            if (waiting.size() < kMost) waiting.push_back({std::move(play), Runtime::Now()});
            Tick();
        }

        bool Free() const { return waiting.empty() && Runtime::Now() >= next; }

        void Tick() {
            const double now = Runtime::Now();
            while (!waiting.empty() && now - waiting.front().since > kPatience) waiting.pop_front();
            if (waiting.empty() || now < next) return;
            next = now + kGap;
            const std::function<void()> play = std::move(waiting.front().play);
            waiting.pop_front();
            play();
        }

    private:
        static constexpr double kGap = 0.055;
        static constexpr double kPatience = 0.8;
        static constexpr std::size_t kMost = 10;

        struct Waiting {
            std::function<void()> play;
            double since;
        };

        std::deque<Waiting> waiting;
        double next = 0.0;
    };
}
