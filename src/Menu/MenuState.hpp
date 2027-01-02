#pragma once

#include <atomic>

namespace MenuState {
    struct Size {
        bool visible;
        float x;
        float y;
        float alpha = 1.0f;
    };

    inline std::atomic<float> scale{1.0f};
    inline std::atomic<bool> rightHanded{false};
    inline std::atomic<bool> cursorOnPanel{false};
    inline std::atomic<bool> pokeInput{false};  // Console design: the free hand presses the panel like a touchscreen
    inline std::atomic<bool> holdToOpen{false};
    inline std::atomic<bool> panelAllowed{true};
    inline std::atomic<bool> hudWanted{false};
    inline std::atomic<bool> hudMode{false};
    inline std::atomic<bool> panelOpen{false};
    inline std::atomic<bool> boardOpen{false};

    Size Animate(bool open);
}
