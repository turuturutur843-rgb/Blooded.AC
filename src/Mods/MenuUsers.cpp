#include "MenuUsers.hpp"
#include "Core.hpp"
#include "Labels.hpp"
#include "Motion.hpp"
#include "Online.hpp"
#include "Room.hpp"

#include <android/log.h>

#include <algorithm>
#include <array>
#include <list>
#include <map>
#include <set>
#include <string>

namespace BloodedVR::MenuUsers {
    using namespace Game;

    namespace {
        constexpr std::uintptr_t kCrownLabel = 2;
        constexpr std::uintptr_t kMyCrownLabel = 3;
        constexpr std::uintptr_t kAdminLabel = 4;
        constexpr std::uintptr_t kMenuUserLabel = 5;
        constexpr float kGold[] = {1.0f, 0.8f, 0.15f};
        constexpr float kAdminColour[] = {0.35f, 0.78f, 1.0f};
        constexpr float kBlood[] = {0.86f, 0.06f, 0.12f};
        constexpr float kMenuUserText[] = {1.0f, 0.55f, 0.58f};

        const char* RoleText(int role) {
            if (role == 1) return "Beta Tester";
            if (role == 2) return "Event Host";
            if (role == Online::kVIP) return "VIP";
            if (role == Online::kCoolPerson) return "Cool Person";
            return nullptr;
        }

        std::array<float, 3> RoleColour(int role) {
            if (role == 1) return {0.4f, 0.95f, 0.5f};
            if (role == 2) return {0.35f, 0.8f, 1.0f};
            if (role == Online::kVIP) return {0.95f, 0.75f, 0.1f};
            if (role == Online::kCoolPerson) return {1.0f, 0.55f, 0.9f};
            return {1.0f, 1.0f, 1.0f};
        }

        struct User {
            Ref<NetPlayer> player;
            int role = 0;
            Online::RoleInfo roleInfo;
        };

        std::list<User> users;
        std::set<std::uint32_t> announced;
        std::size_t lastSeen = 0;
        std::size_t lastHere = 0;

        std::uint32_t Id(NetPlayer* other) {
            return other ? static_cast<std::uint32_t>(other->PlayerID()) : 0;
        }

        std::uint32_t MyId() {
            NetPlayer* local = NetPlayer::Local();
            return local ? static_cast<std::uint32_t>(local->PlayerID()) : 0;
        }

        void Greet(std::uint32_t id, const std::string& name, int role) {
            if (!announced.insert(id).second) return;
            if (role == Online::kOwner) Runtime::Notify("Owner", name + " made Blooded.AC and is here");
            else Runtime::Notify("Menu User", name + " is using Blooded.AC");
        }

        void Exchange(const std::vector<NetPlayer*>& others) {
            const std::uint32_t mine = MyId();
            const auto roles = Online::Room();
            const auto roleInfos = Online::RoomRoleInfos();
            users.clear();
            std::set<std::uint32_t> present;
            for (NetPlayer* other : others) {
                const std::uint32_t id = Id(other);
                const auto found = roles.find(id);
                if (id == 0 || id == mine || found == roles.end()) continue;
                present.insert(id);
                User& user = users.emplace_back();
                user.player.Set(other);
                user.role = found->second;
                const auto foundRoleInfo = roleInfos.find(id);
                if (foundRoleInfo != roleInfos.end()) user.roleInfo = foundRoleInfo->second;
                Greet(id, other->DisplayName(), user.role);
            }
            if (roles.size() != lastHere || users.size() != lastSeen) {
                lastHere = roles.size();
                lastSeen = users.size();
                __android_log_print(ANDROID_LOG_INFO, "Blooded.AC", "menu users: the server lists %d in this room, %d found among %d players", static_cast<int>(lastHere), static_cast<int>(lastSeen), static_cast<int>(others.size()));
            }
            std::erase_if(announced, [&](std::uint32_t id) { return !present.contains(id); });
        }

        ::Transform* HeadOf(const User& user) {
            NetPlayer* other = user.player.Get();
            ::Transform* head = other ? other->Part("head") : nullptr;
            return head && head->Alive() ? head : nullptr;
        }

        void DrawOwner(std::uintptr_t label, Vector3 middle, float size) {
            Labels::DrawCrown(middle, size, {kGold[0], kGold[1], kGold[2]});
            Labels::Draw(label, "Owner", middle + kUp * (size * 0.8f), size * 0.5f, {kGold[0], kGold[1], kGold[2]});
        }

        float LabelSize(Vector3) {
            return 0.24f;
        }

        void DrawTheirs(Vector3 head) {
            const float size = LabelSize(head);
            DrawOwner(kCrownLabel, head + kUp * (0.42f + size * 0.5f), size);
        }

        void DrawAdmin(Vector3 head) {
            const float size = LabelSize(head);
            const Vector3 middle = head + kUp * (0.42f + size * 0.5f);
            Labels::DrawWrench(middle, size * 0.78f, {kAdminColour[0], kAdminColour[1], kAdminColour[2]});
            Labels::Draw(kAdminLabel, "Admin", middle + kUp * (size * 0.72f), size * 0.5f,
                         {kAdminColour[0], kAdminColour[1], kAdminColour[2]});
        }

        void DrawRoleBadge(std::uintptr_t label, Vector3 head, const Online::RoleInfo& role, float offset = 0.42f) {
            if (role.name.empty()) return;
            const float size = LabelSize(head);
            const Vector3 middle = head + kUp * (offset + size * 0.5f);
            const std::array<float, 3> colour{0.78f, 0.48f, 1.0f};
            Labels::DrawImage(label, Online::RoleIcon(role.id), middle + kUp * (size * 0.78f), size * 0.62f);
            Labels::Draw(label, role.name, middle, size * 0.5f, colour);
        }

        void DrawMine() {
            constexpr float kAbove = 0.52f;
            constexpr float kSize = 0.12f;
            ::Transform* head = player->Head();
            const Vector3 middle = head->GetPosition() + kUp * kAbove;
            if (Online::Role() == Online::kOwner) DrawOwner(kMyCrownLabel, middle, kSize);
            else if (Online::Role() == Online::kAdmin) {
                Labels::DrawWrench(middle, kSize * 0.9f, {kAdminColour[0], kAdminColour[1], kAdminColour[2]});
                Labels::Draw(kAdminLabel, "Admin", middle + kUp * (kSize * 0.72f), kSize * 0.5f,
                             {kAdminColour[0], kAdminColour[1], kAdminColour[2]});
            }
        }


        bool Supported() {
            return NetPlayer::Type().GetMethod("get_playerID", 0).IsValid()
                    && NetPlayer::Type().GetMethod("get_localPlayer", 0).IsValid();
        }
    }

    void Update(const std::vector<NetPlayer*>& others) {
        constexpr int kMostErrors = 5;
        static const bool supported = Supported();
        static int errors = 0;
        if (!supported || errors >= kMostErrors) return;
        try {
            const std::uint32_t mine = MyId();
            NetPlayer* local = NetPlayer::Local();
            Exchange(others);
            errors = 0;
        } catch (...) {
            ++errors;
            users.clear();
            if (errors == kMostErrors) Runtime::Notify("Menu Users", "Stopped after an error");
        }
    }

    void Tick() {
        for (const User& user : users) {
            ::Transform* head = HeadOf(user);
            if (!head) continue;
            const Vector3 position = head->GetPosition();
            const std::uint32_t id = Id(user.player.Get());
            if (user.role == Online::kOwner) DrawTheirs(position);
            else if (user.role == Online::kAdmin) DrawAdmin(position);
            else if (!user.roleInfo.name.empty()) {
                const std::uintptr_t key = static_cast<std::uintptr_t>((static_cast<std::uint64_t>(user.roleInfo.id) << 32) | id);
                DrawRoleBadge(key, position, user.roleInfo);
            } else if (const char* role = RoleText(user.role)) {
                const float size = LabelSize(position);
                const float drop = size * 0.5f;
                const Vector3 middle = position + kUp * (0.62f + drop * 0.5f);
                const std::uintptr_t key = static_cast<std::uintptr_t>(0x10000u + id);
                const auto colour = RoleColour(user.role);
                Labels::Draw(key, role, middle, size * 0.5f, {colour[0], colour[1], colour[2]});
            } else {
                const float size = LabelSize(position);
                const float drop = size * 0.5f;
                const Vector3 middle = position + kUp * (0.62f + drop * 0.5f);
                Labels::DrawDrop(middle, drop, {kBlood[0], kBlood[1], kBlood[2]});
                Labels::Draw(kMenuUserLabel, "Menu User", middle - kUp * (drop * 0.78f), size * 0.26f,
                             {kMenuUserText[0], kMenuUserText[1], kMenuUserText[2]});
            }
        }
        if (Online::Role() == Online::kOwner || Online::Role() == Online::kAdmin) DrawMine();
        else if (Online::Role() > 0 && player && player->Head()) {
            const Online::RoleInfo info = Online::MyRoleInfo();
            if (!info.name.empty()) {
                const std::uintptr_t key = static_cast<std::uintptr_t>((static_cast<std::uint64_t>(info.id) << 32) | MyId());
                DrawRoleBadge(key, player->Head()->GetPosition(), info, 0.52f);
            }
        }
    }

    int Role(NetPlayer* other) {
        const auto found = std::find_if(users.begin(), users.end(), [other](const User& user) { return user.player.Get() == other; });
        return found == users.end() ? -1 : found->role;
    }

    std::uint32_t NumberOf(NetPlayer* other) { return Id(other); }

    std::vector<std::pair<std::uint32_t, std::string>> InRoom() {
        std::vector<std::pair<std::uint32_t, std::string>> people;
        for (const User& user : users) {
            NetPlayer* other = user.player.Get();
            if (!other) continue;
            const std::uint32_t id = Id(other);
            if (id) people.emplace_back(id, other->DisplayName());
        }
        return people;
    }

    std::map<std::uint32_t, Vector3> Heads() {
        std::map<std::uint32_t, Vector3> positions;
        for (const User& user : users) {
            if (::Transform* head = HeadOf(user)) positions[Id(user.player.Get())] = head->GetPosition();
        }
        return positions;
    }

    std::string RoomKey() { return Room::Code(); }

    void Register() {
    }
}
