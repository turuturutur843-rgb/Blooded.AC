#pragma once

namespace BloodedVR::MobAccess {
    void Register();
    bool Unlocked();
    void ArmUnlock();
    void CancelUnlock();
    void Relock();
    void Tick();
    bool Arming();
    double ArmProgress();
}
