#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace BloodedVR::Net { struct Expected; }

namespace BloodedVR::Online {
    inline constexpr int kAdmin = 3;
    inline constexpr int kOwner = 4;
    inline constexpr int kVIP = 5;
    inline constexpr int kCoolPerson = 6;

    using Saved = std::function<void(bool worked, const std::string& codeOrProblem)>;
    using Found = std::function<void(bool worked, const std::string& nameOrProblem, const std::string& data)>;

    struct Show {
        std::string name;
        int id = 0;
        std::uint32_t by = 0;
        bool mine = false;
        double start = 0.0;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float yaw = 0.0f;
    };

    using Told = std::function<void(bool worked, const std::string& problem)>;
    using BotItem = std::pair<std::string, std::string>;
    using Heard = std::function<void(const std::string& by, const std::string& payload)>;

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

    struct RoleInfo {
        int id = 0;
        std::string name;
    };

    void Tick(const std::string& room, std::uint32_t id, const std::string& displayName);
    bool Connected();
    bool MicSharing();
    void SetMicSharing(bool enabled);
    int MicListeners();
    void MicAudio(const float* data, int count, int channels, int rate);
    void MicAudio(const std::int16_t* data, int count, int channels, int rate);
    int Count();
    int Role();
    std::string Status();
    bool BotAIEnabled();
    bool FishVoiceEnabled();
    void BotAI(const std::string& text, const std::string& speaker, const std::vector<BotItem>& items, const std::vector<std::string>& players, const std::vector<std::string>& mods, Found done);
    void BotVoice(const std::string& text, Found done);
    int Build();
    int NewestBuild();
    bool Outdated();
    bool Banned();
    std::string BanReason();
    std::string BanUntil();
    bool PermanentBan();
    int BanRemainingSeconds();
    std::map<std::uint32_t, int> Room();
    std::map<std::uint32_t, RoleInfo> RoomRoleInfos();
    RoleInfo MyRoleInfo();
    std::string RoleIcon(int id);
    int RoomCount();
    void SetBlackHole(bool active, float x, float y, float z, float size, int phase);
    void SetRoomTeleportsEnabled(bool enabled);
    bool RequestRoomTeleport(float x, float y, float z);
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
    void SetJoinable(bool on, const std::string& room);
    void JoinRandom(Found done);
    void OwnerPoke(std::uint32_t net, const std::string& room, const std::string& payload, Told done);
    void OwnerGrant(std::uint32_t net, const std::string& room, int role, Told done);
    void SetHeard(Heard listener);
    void SaveBuild(const std::string& name, const std::string& data, Saved done);
    void FindBuild(const std::string& code, Found done);
    void DeleteBuild(const std::string& code);
    std::optional<Show> CurrentShow();
    void PlayShow(const std::string& name, float x, float y, float z, float yaw, Told done);
    void StopShow(Told done);
    void SkipShow(Told done);
    std::string EventText(const std::string& show, const std::string& file);
    void EventFile(const std::string& show, const std::string& file, const std::filesystem::path& target, const Net::Expected& expected, const std::function<bool(std::size_t)>& progress);
}
