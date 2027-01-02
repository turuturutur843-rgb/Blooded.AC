#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace BloodedVR::Sound {
    void MenuOpened();
    void MenuClosed();
    void Pressed();
    void TalkStart();
    void TalkAudio(const std::int16_t* samples, int count);
    void TalkStop();
    void InstallHooks();
}

namespace BloodedVR::SoundBoard {
    const std::filesystem::path& Folder();
    std::vector<std::string> Files(const std::filesystem::path& folder);
    std::vector<std::string> Names();
    bool Playing(const std::string& name);
    bool Started(const std::string& name);
    void Toggle(const std::string& name);
    void Play(const std::string& name, double dance);
    void PlayAt(const std::string& name, double start);
    void PlayPathAt(const std::string& name, const std::filesystem::path& file, double start);
    void Wake();
    bool Awake();
    std::vector<float> Read(const std::filesystem::path& file, double seconds);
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
