#pragma once

#include "Core.hpp"

namespace BloodedVR {
    struct Pace {
        double next = 0.0;

        bool Due(double gap) {
            const double now = Runtime::Now();
            if (now < next) return false;
            next = now + gap;
            return true;
        }
    };
}
