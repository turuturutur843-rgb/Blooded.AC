#include "HurtPlayers.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Hurt.hpp"

namespace BloodedVR::HurtPlayers {
    namespace {
        Mod* mod = nullptr;
    }

    bool Active() { return mod && mod->enabled.load() && Hurt::Supported(); }

    void Register() {
        using namespace Registry;
        mod = &AddToggle(Category::kWeapons, "Powers Hurt Players",
                         "Makes every ability (jutsus, Dragon Ball, Air Strike, missiles, water, black hole, blasts) also hurt other players",
                         [] {}, [] { Hurt::Clear(); }, [] { Hurt::Clear(); });
        mod->supported = Hurt::Supported;
    }
}

namespace BloodedVR::Hurt {
    bool Active() { return HurtPlayers::Active(); }
    int Damage() { return BloodedVR::Options::hurtDamage.Int(); }
}
