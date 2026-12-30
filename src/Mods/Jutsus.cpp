#include "Jutsus.hpp"
#include "AlmightyPush.hpp"
#include "Blast.hpp"
#include "Chidori.hpp"
#include "Clones.hpp"
#include "Cloud.hpp"
#include "Fireball.hpp"
#include "Planet.hpp"
#include "Rasengan.hpp"
#include "Rasenshuriken.hpp"
#include "Splash.hpp"
#include "Substitution.hpp"
#include "Susanoo.hpp"
#include "WaterDragon.hpp"

namespace BloodedVR::Jutsus {
    void Register() {
        Rasengan::Register();
        Rasenshuriken::Register();
        Chidori::Register();
        Fireball::Register();
        WaterDragon::Register();
        Clones::Register();
        Substitution::Register();
        AlmightyPush::Register();
        Susanoo::Register();
        Planet::Register();
    }

    void Tick() {
        WaterDragon::Tick();
        Substitution::Tick();
        Planet::Tick();
        Splash::Tick();
        Blast::Tick();
        Cloud::Tick();
    }
}
