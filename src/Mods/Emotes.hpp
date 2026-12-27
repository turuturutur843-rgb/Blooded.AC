#pragma once

namespace BloodedVR::Emotes {
    bool Dancing();
    bool Choosing();
    void Register();
    void InstallHooks();
    void Tick(bool menuPressed, bool newFrame);
}
