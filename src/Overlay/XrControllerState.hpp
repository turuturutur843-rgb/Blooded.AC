#pragma once

#include <atomic>



struct GameInputState {
    static inline std::atomic<float> left_trigger{0.0f};
    static inline std::atomic<float> right_trigger{0.0f};
    static inline std::atomic<float> right_grip{0.0f};
    static inline std::atomic<bool>  a_button{false};
    static inline std::atomic<float> right_stick_y{0.0f};
};



inline std::atomic<bool> g_holdableMenu{false};

struct XRControllerState {
    static inline float right_pos[3] = {0.0f, 0.0f, 0.0f};
    static inline float right_dir[3] = {0.0f, 0.0f, -1.0f};
    static inline float right_grip = 0.0f;
    static inline float right_trigger = 0.0f;
    static inline bool right_valid = false;
};
