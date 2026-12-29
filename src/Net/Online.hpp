#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace BloodedVR::Online {
    inline constexpr int kAdmin = 3;
    inline constexpr int kOwner = 4;

    using Saved = std::function<void(bool worked, const std::string& codeOrProblem)>;
    using Found = std::function<void(bool worked, const std::string& nameOrProblem, const std::string& data)>;

    struct RemoteRequest {
        std::uint32_t id = 0;
        std::string name;
        std::string token;
    };

    struct BlackHoleState {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float size = 0.0f;
        int phase = 0;
    };

    void Tick(const std::string& room, std::uint32_t id, const std::string& displayName);
    bool Connected();
    bool SpectateSharing();
    void SetSpectateSharing(bool enabled);
    bool SpectateWatching();
    void SetSpectateWatching(bool enabled);
    void SendSpectateFrame(const std::string& frame);
    std::vector<std::string> SpectateFrames();
    bool SpectateAudioSharing();
    void SetSpectateAudioSharing(bool enabled);
    bool SpectateAudioWatching();
    void SetSpectateAudioWatching(bool enabled);
    int SpectateAudioListeners();
    bool SpectateAudioSource(std::uint32_t id);
    bool SpectateAudioSource(std::uint32_t id);
    bool SpectateAudioMuted(std::uint32_t id);
    void SetSpectateAudioMuted(std::uint32_t id, bool muted);
    std::vector<std::pair<std::uint32_t, std::string>> SpectatePlayers();
    bool MicSharing();
    void SetMicSharing(bool enabled);
    int MicListeners();
    void MicAudio(const float* data, int count, int channels, int rate);
    void MicAudio(const std::int16_t* data, int count, int channels, int rate);
    int Count();
    int Role();
    std::string Status();
    int Build();
    int NewestBuild();
    bool Outdated();
    bool Banned();
    std::string BanReason();
    std::string BanUntil();
    bool PermanentBan();
    int BanRemainingSeconds();
    std::map<std::uint32_t, int> Room();
    int RoomCount();
    void SetBlackHole(bool active, float x, float y, float z, float size, int phase);
    std::map<std::uint32_t, BlackHoleState> BlackHoles();
    void RequestRemote(std::uint32_t id);
    void RespondRemote(const std::string& token, bool accept);
    void RevokeRemote();
    void RemoteSetMod(const std::string& name, bool enabled);
    void RemotePressMod(const std::string& name);
    void RemoteToggleSetting(const std::string& key);
    void RemoteStepSetting(const std::string& key, int direction);
    std::vector<RemoteRequest> RemoteRequests();
    bool RemoteActive();
    bool RemoteController();
    bool RemotePending();
    std::string RemotePeer();
    void SaveBuild(const std::string& name, const std::string& data, Saved done);
    void FindBuild(const std::string& code, Found done);
    void DeleteBuild(const std::string& code);
}
