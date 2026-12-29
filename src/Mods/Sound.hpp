#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace BloodedVR::Sound {
    void MenuOpened();
    void MenuClosed();
    void Pressed();
    void InstallHooks();
    void ReceiveLiveAudio(const std::string& pcm);
    void ClearLiveAudio();
}

namespace BloodedVR::SoundBoard {
    std::vector<std::string> Names();
    bool Playing(const std::string& name);
    bool Started(const std::string& name);
    void Toggle(const std::string& name);
    void Play(const std::string& name, double dance);
    void Wake();
    double Lead();
    double DanceSpeed();
    int DanceRestarts();
    void Prepare(const std::string& name);
    void PlayBuiltIn(const std::string& name);
    void PlaySamples(const std::string& name, const std::vector<std::int16_t>& speech, int rate);
    void PlayAudio(const std::string& name, const std::string& encoded);
    bool FreeFor(const std::string& name);
    void Stop();
    void Reload();
    void ShowFolder();
}
