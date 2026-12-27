#pragma once

#include "Game.hpp"
#include "InstrumentShape.hpp"

namespace BloodedVR::Instruments {
    bool Supported(bool theremin);
    ::Component* Find(::Component* object, bool theremin);
    bool Ready(::Component* part);
    Shape Measure(::Component* part, ::Transform* root, bool theremin);
    void TurnOn(::Component* theremin);
    void SetHands(::Component* theremin, float pitch, float volume);
    void Hear(::Component* theremin, float frequency, float volume);
    bool CanStrum();
    void Strum(::Component* ukulele, float frequency, float volume);
}
