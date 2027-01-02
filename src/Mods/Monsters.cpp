#include "Monsters.hpp"

namespace BloodedVR::Monsters {
    using namespace Game;

    BNM::Class NewerType() {
        static const BNM::Class type("AnimalCompany.Monsters", "Monster", BNM::Image("AnimalCompany.dll"));
        return type;
    }

    bool Newer(::Component* monster) { return NewerType().IsValid() && BNM::IsA(monster, NewerType()); }

    bool Ready(::Component* monster) {
        static BNM::Method<bool> spawned = Find("NetworkExtensions").GetMethod("IsSpawned", 1);
        return !spawned.IsValid() || spawned(monster);
    }
}
