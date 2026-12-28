#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>

namespace BloodedVR::Online {
    inline constexpr int kAdmin = 3;
    inline constexpr int kOwner = 4;

    using Saved = std::function<void(bool worked, const std::string& codeOrProblem)>;
    using Found = std::function<void(bool worked, const std::string& nameOrProblem, const std::string& data)>;

    struct BlackHoleState {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float size = 0.0f;
        int phase = 0;
    };

    void Tick(const std::string& room, std::uint32_t id, const std::string& displayName);
    bool Connected();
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
    void SaveBuild(const std::string& name, const std::string& data, Saved done);
    void FindBuild(const std::string& code, Found done);
    void DeleteBuild(const std::string& code);
}
