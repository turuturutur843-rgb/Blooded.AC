#pragma once

namespace BloodedVR::HandMenu {
    struct Buttons {
        bool menu = false;
        bool menuGrip = false;
    };

    void Tick(const Buttons& buttons);
    void Close();
    bool IsOpen();
}
