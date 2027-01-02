#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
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
        std::string room;
        std::uint32_t by = 0;
        bool mine = false;
        bool everywhere = false;
        bool placed = true;
        bool guard = false;
        double start = 0.0;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float yaw = 0.0f;
    };

    struct OpenRoom {
        std::string code;
        int mode = -1;
        std::string version;
        std::string region;
        int players = 0;
        int most = 0;
        bool operator==(const OpenRoom&) const = default;
    };

    struct Car {
        std::vector<int> look;
        std::vector<std::uint32_t> items;
        bool operator==(const Car&) const = default;
    };

    struct SeenCar : Car {
        std::vector<int> live;
        double heard = 0.0;
    };

    using Told = std::function<void(bool worked, const std::string& problem)>;
    using Met = std::function<void(bool worked, const std::string& problem, const OpenRoom& room)>;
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
    bool DiscordLinked();
    std::string DiscordLinkCode();
    int DiscordLinkRemainingSeconds();
    std::string DiscordInvite();
    void StartDiscordLink();
    void CancelDiscordLink();
    void OpenDiscord();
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
    void SetJoinable(const std::optional<OpenRoom>& room);
    void JoinRandom(Found done);
    void JoinRandom(const std::string& version, const std::string& region, Met done);
    std::string Mine();
    std::string Newest();
    bool Locked();
    void SetHurry(bool on);
    void Question(const std::string& text, Told done);
    void Tell(const std::string& text);
    void StandIn(const std::string& room);
    bool Protected();
    std::uint32_t Me();
    std::string MyRoom();
    void SetMusic(bool on);
    std::set<std::uint32_t> Music();
    void SetCar(const std::optional<Car>& car);
    void CarLive(const std::vector<int>& live);
    std::map<std::uint32_t, SeenCar> Cars();
    void SendMessage(const std::string& text, const std::string& to, std::uint32_t user, Told done);
    void StopMessage(Told done);
    void SetMessage(std::function<void(const std::string&)> listener);
    void ProtectShow(bool on, Told done);
    void PlaceShow(const Show& show);
    void OwnerPoke(std::uint32_t net, const std::string& room, const std::string& payload, Told done);
    void OwnerGrant(std::uint32_t net, const std::string& room, int role, Told done);
    void SetHeard(Heard listener);
    void SaveBuild(const std::string& name, const std::string& data, Saved done);
    void FindBuild(const std::string& code, Found done);
    void DeleteBuild(const std::string& code);
    std::optional<Show> CurrentShow();
    void PlayShow(const std::string& name, float x, float y, float z, float yaw, Told done);
    void PlayShow(const Show& show, Told done);
    void StopShow(Told done);
    void SkipShow(Told done);
    std::string EventText(const std::string& show, const std::string& file);
    void EventFile(const std::string& show, const std::string& file, const std::filesystem::path& target, const Net::Expected& expected, const std::function<bool(std::size_t)>& progress);
}
