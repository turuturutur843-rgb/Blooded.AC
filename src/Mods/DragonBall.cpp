#include "DragonBall.hpp"
#include "DestructoDisc.hpp"
#include "InstantTransmission.hpp"
#include "Kamehameha.hpp"
#include "KiBlasts.hpp"
#include "SpiritBomb.hpp"
#include "SuperSaiyan.hpp"

namespace BloodedVR::DragonBall {
    void Register() {
        SuperSaiyan::Register();
        Kamehameha::Register();
        KiBlasts::Register();
        SpiritBomb::Register();
        DestructoDisc::Register();
        InstantTransmission::Register();
    }
}
