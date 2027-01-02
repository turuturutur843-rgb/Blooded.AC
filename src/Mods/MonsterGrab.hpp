#pragma once

namespace BloodedVR::MonsterGrab {
    void Register();
    void InstallHooks();
    bool Refuse(bool attach, void* holder);
    bool StopsHit(const void* source);
    bool StopsPush();
}
