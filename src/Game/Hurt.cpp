#include "Hurt.hpp"

#include "Core.hpp"
#include "Mods.hpp"

#include <algorithm>
#include <cstdint>
#include <unordered_map>

namespace BloodedVR::Hurt {
    using namespace Game;

    namespace {
        constexpr double kGap = 0.3;
        std::unordered_map<void*, double> next;

        struct Source {
            std::uint8_t team;
            std::uint32_t object;
            std::int32_t behaviour;
            std::int32_t player;
            std::uint8_t flags;
        };

        bool Has() {
            return HasMethod("NetPlayer", "PlayerHit", 4)
                   && HasMethod("DamageSourceInfo", "get_LocalPlayer", 0)
                   && NetPlayer::Type().IsValid();
        }

        BNM::Method<void>& Method() {
            static BNM::Method<void> method = NetPlayer::Type().GetMethod("PlayerHit", {"damage", "hitTransform", "force", "sourceInfo"});
            return method;
        }

        BNM::Method<void>& KillMethod() {
            static BNM::Method<void> method = NetPlayer::Type().GetMethod("RPC_DoPlayerDie", {"isDie", "trueDeath"});
            return method;
        }

        BNM::Method<void>& PushMethod() {
            static BNM::Method<void> method = NetPlayer::Type().GetMethod("RPC_AddForce", {"force"});
            return method;
        }

        BNM::Method<Source>& LocalSource() {
            static BNM::Method<Source> method = Find("DamageSourceInfo").GetMethod("get_LocalPlayer", 0);
            return method;
        }

        ::Transform* HitTransform() {
            if (!player) return nullptr;
            ::Transform* hand = player->RightHand();
            return (hand && hand->Alive()) ? hand : player->Head();
        }
    }

    bool Supported() {
        static const bool ok = Has();
        return ok;
    }

    bool PushSupported() {
        static const bool ok = Supported() && PushMethod().IsValid();
        return ok;
    }

    bool KillSupported() {
        static const bool ok = Supported() && KillMethod().IsValid() && Method().IsValid() && LocalSource().IsValid();
        return ok;
    }

    bool Active();
    int Damage();

    bool Ready(NetPlayer* who) {
        if (!who) return false;
        const double now = Runtime::Now();
        auto it = next.find(who);
        if (it != next.end() && now < it->second) return false;
        next[who] = now + kGap;
        return true;
    }

    void One(NetPlayer* who, Vector3 point, Vector3 force) {
        if (!Supported() || !who || !who->Alive() || who->IsMine()) return;
        ::Transform* hand = HitTransform();
        if (!hand) return;
        auto& call = Method();
        auto& src = LocalSource();
        if (call.IsValid() && src.IsValid()) call[who](Damage(), hand, force, src());
        auto& push = PushMethod();
        if (push.IsValid()) {
            const float kick = static_cast<float>(Damage()) * 0.15f;
            const Vector3 dir = force.sqrMagnitude() > 0.0001f ? force : Vector3(0.0f, 1.0f, 0.0f);
            push[who](Vector3::Normalize(dir) * kick);
        }
        if (BloodedVR::Options::hurtKill.On()) {
            auto& kill = KillMethod();
            if (kill.IsValid()) kill[who](true, true);
        }
    }

    int Scan(const std::function<bool(NetPlayer*, Vector3)>& inside) {
        if (!Active()) return 0;
        int count = 0;
        std::unordered_map<void*, bool> present;
        for (NetPlayer* other : Mods::OtherPlayers()) {
            if (!other || !other->Alive()) continue;
            present[other] = true;
            ::Transform* head = other->Part("head");
            if (!head || !head->Alive()) continue;
            const Vector3 body = head->GetPosition();
            if (!inside(other, body)) continue;
            if (!Ready(other)) continue;
            One(other, body, Vector3());
            ++count;
        }
        std::erase_if(next, [&present](const auto& entry) { return !present.contains(entry.first); });
        return count;
    }

    void Push(NetPlayer* who, Vector3 force) {
        if (!PushSupported() || !who || !who->Alive() || who->IsMine()) return;
        PushMethod()[who](force);
    }

    void Kill(NetPlayer* who) {
        if (!KillSupported() || !who || !who->Alive() || who->IsMine()) return;
        ::Transform* hand = HitTransform();
        if (!hand) return;
        Method()[who](999, hand, Vector3(0.0f, 2.0f, 0.0f), LocalSource()());
        KillMethod()[who](true, true);
    }

    int AtPoint(Vector3 centre, float radius) {
        const float sqr = radius * radius;
        return Scan([centre, sqr](NetPlayer*, Vector3 body) {
            const Vector3 head = body + Vector3(0.0f, 0.0f, 0.0f);
            const Vector3 chest = body + Vector3(0.0f, -0.4f, 0.0f);
            return (head - centre).sqrMagnitude() < sqr || (chest - centre).sqrMagnitude() < sqr;
        });
    }

    int AlongBeam(Vector3 from, Vector3 to, float radius) {
        const Vector3 path = to - from;
        const float length = std::max(path.sqrMagnitude(), 0.0001f);
        const float sqr = radius * radius;
        return Scan([from, path, length, sqr](NetPlayer*, Vector3 body) {
            const float share = std::clamp(Vector3::Dot(body - from, path) / length, 0.0f, 1.0f);
            const Vector3 closest = from + path * share;
            return (body - closest).sqrMagnitude() < sqr;
        });
    }

    void Clear() { next.clear(); }
}
