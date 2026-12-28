#include "Instruments.hpp"

namespace BloodedVR::Instruments {
    using namespace Game;

    namespace {
        struct Box {
            Vector3 centre;
            Vector3 extents;
        };

        BNM::Class Theremin() {
            static BNM::Class type = Game::Find("Theremin");
            return type;
        }

        BNM::Class Ukulele() {
            static BNM::Class type = Game::Find("StringInstrument");
            return type;
        }

        ::Transform* Part(::Component* owner, BNM::Class type, const char* field) {
            auto* part = BNM::Field<::Transform*>(type.GetField(field))[static_cast<void*>(owner)].Get();
            return part && part->Alive() ? part : nullptr;
        }

        Shape MeasureTheremin(::Component* part, ::Transform* root, Quaternion back) {
            ::Transform* pitch = Part(part, Theremin(), "_pitchControl");
            ::Transform* volume = Part(part, Theremin(), "_volumeControl");
            if (!pitch || !volume) return {};
            const Vector3 middle = (pitch->GetPosition() + volume->GetPosition()) * 0.5f - root->GetPosition();
            return StandUp(back * pitch->GetUp(), back * (pitch->GetPosition() - volume->GetPosition()), back * middle);
        }

        Shape MeasureUkulele(::Component* part, ::Transform* root, Quaternion back) {
            ::Transform* start = Part(part, Ukulele(), "_fretStart");
            ::Transform* end = Part(part, Ukulele(), "_fretEnd");
            if (!start || !end) return {};
            const Vector3 strings = BNM::Field<Box>(Ukulele().GetField("_fretBounds"))[static_cast<void*>(part)].Get().centre;
            return HoldNeck(back * start->GetRotation(), back * (end->GetPosition() - root->GetPosition()), strings);
        }
    }

    bool Supported(bool theremin) {
        if (!HasMethod("NetworkExtensions", "IsSpawned", 1)) return false;
        if (!theremin) {
            return HasMethod("StringInstrument", "SendStrum", 2) && HasField("StringInstrument", "_globalStrumLimiter") && HasField("StringInstrument", "_fretStart") &&
                   HasField("StringInstrument", "_fretEnd") && HasField("StringInstrument", "_fretBounds");
        }
        return HasMethod("Theremin", "get_isOn", 0) && HasMethod("Theremin", "set_isOn", 1) && HasMethod("Theremin", "set_pitchInput", 1) && HasMethod("Theremin", "set_volumeInput", 1) &&
               HasMethod("ThereminSound", "UpdateInputs", 2) && HasField("Theremin", "_thereminSound") && HasField("Theremin", "_pitchControl") && HasField("Theremin", "_volumeControl");
    }

    ::Component* Find(::Component* object, bool theremin) {
        ::Component* part = object->GetComponentInChildren((theremin ? Theremin() : Ukulele()).GetMonoType(), true);
        return part && part->Alive() ? part : nullptr;
    }

    bool Ready(::Component* part) {
        static BNM::Method<bool> spawned = Game::Find("NetworkExtensions").GetMethod("IsSpawned", 1);
        return spawned(part);
    }

    Shape Measure(::Component* part, ::Transform* root, bool theremin) {
        const Quaternion back = Undo(root->GetRotation());
        return theremin ? MeasureTheremin(part, root, back) : MeasureUkulele(part, root, back);
    }

    void TurnOn(::Component* theremin) {
        static BNM::Method<bool> isOn = Theremin().GetMethod("get_isOn", 0);
        static BNM::Method<void> turnOn = Theremin().GetMethod("set_isOn", 1);
        static BNM::Method<void> show = Theremin().GetMethod("HandleIsOnChanged", 0);
        if (!isOn[theremin]()) {
            turnOn[theremin](true);
            if (show.IsValid()) show[theremin]();
        }
        auto* script = reinterpret_cast<::Behaviour*>(theremin);
        if (script->GetEnabled()) script->SetEnabled(false);
    }

    void SetHands(::Component* theremin, float pitch, float volume) {
        static BNM::Method<void> setPitch = Theremin().GetMethod("set_pitchInput", 1);
        static BNM::Method<void> setVolume = Theremin().GetMethod("set_volumeInput", 1);
        setPitch[theremin](pitch);
        setVolume[theremin](volume);
    }

    void Hear(::Component* theremin, float frequency, float volume) {
        static BNM::Field<::Component*> field = Theremin().GetField("_thereminSound");
        static BNM::Method<void> update = Game::Find("ThereminSound").GetMethod("UpdateInputs", 2);
        ::Component* sound = field[static_cast<void*>(theremin)].Get();
        if (sound && sound->Alive()) update[sound](frequency, volume);
    }

    bool CanStrum() {
        static BNM::Field<Il2CppObject*> limiter = Ukulele().GetField("_globalStrumLimiter");
        static BNM::Method<bool> busy = BNM::Class("AnimalCompany.Utilities", "ActionRateLimiter").GetMethod("get_IsInCooldown", 0);
        Il2CppObject* current = limiter.Get();
        return !current || !busy.IsValid() || !busy[current]();
    }

    void Strum(::Component* ukulele, float frequency, float volume) {
        static BNM::Method<void> send = Ukulele().GetMethod("SendStrum", 2);
        send[ukulele](frequency, volume);
    }
}
