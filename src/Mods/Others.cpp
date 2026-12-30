#include "Others.hpp"
#include "Mods.hpp"
#include "Pace.hpp"

#include <algorithm>

namespace BloodedVR::Others {
    using namespace Game;

    namespace {
        Vector3 Body(Vector3 head, Vector3 position) {
            constexpr float kTall = 1.0f;
            return {head.x, std::clamp(position.y, head.y - kTall, head.y), head.z};
        }
    }

    const std::vector<Vector3>& Heads() {
        constexpr double kFresh = 0.05;
        static std::vector<Vector3> heads;
        static Pace look;
        if (!look.Due(kFresh)) return heads;
        heads.clear();
        for (NetPlayer* other : Mods::OtherPlayers()) {
            ::Transform* head = other->Part("head");
            if (head && head->Alive()) heads.push_back(head->GetPosition());
        }
        return heads;
    }

    float Nearest(Vector3 position) {
        constexpr float kNobody = 1000.0f;
        float nearest = kNobody;
        for (const Vector3& head : Heads()) nearest = std::min(nearest, Vector3::Distance(Body(head, position), position));
        return nearest;
    }

    float Nearest(Vector3 from, Vector3 to) {
        constexpr int kPieces = 6;
        float nearest = Nearest(from);
        for (int i = 1; i <= kPieces; ++i) nearest = std::min(nearest, Nearest(Vector3::Lerp(from, to, static_cast<float>(i) / kPieces)));
        return nearest;
    }

    bool Ahead(Vector3 position, Vector3 way, float range) {
        constexpr float kSideways = 0.2f;
        const auto& heads = Heads();
        return std::any_of(heads.begin(), heads.end(), [&](const Vector3& head) {
            const Vector3 path = Body(head, position) - position;
            const float distance = path.magnitude();
            return distance < range && Vector3::Dot(path, way) >= kSideways * distance;
        });
    }
}
