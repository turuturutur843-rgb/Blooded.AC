#include "Drive.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Game {
    namespace {
        struct Bounds {
            Vector3 centre;
            Vector3 extents;
        };

        float WorldScale(::Component* object) {
            static BNM::Method<Vector3> lossy = ::Transform::GetClass().GetMethod("get_lossyScale", 0);
            return lossy.IsValid() ? std::fabs(lossy[object->GetTransform()]().x) : 1.0f;
        }
    }

    ItemShape Measure(::Component* object) {
        static BNM::Method<Bounds> read = ::Renderer::GetClass().GetMethod("get_bounds", 0);
        ItemShape shape;
        ::GameObject* holder = object->GetGameObject();
        auto* renderers = holder && read.IsValid() ? holder->GetComponentsInChildren(::MeshRenderer::GetType()) : nullptr;
        if (!renderers) return shape;
        bool found = false;
        Vector3 low;
        Vector3 high;
        for (::Component* renderer : renderers->ToVector()) {
            if (!renderer || !renderer->Alive()) continue;
            const Bounds bounds = read[renderer]();
            const Vector3 from = bounds.centre - bounds.extents;
            const Vector3 to = bounds.centre + bounds.extents;
            low = found ? Vector3(std::min(low.x, from.x), std::min(low.y, from.y), std::min(low.z, from.z)) : from;
            high = found ? Vector3(std::max(high.x, to.x), std::max(high.y, to.y), std::max(high.z, to.z)) : to;
            found = true;
        }
        if (!found) return shape;
        const Vector3 size = high - low;
        const float longest = std::max({size.x, size.y, size.z});
        if (!std::isfinite(longest) || longest < 0.02f || longest > 6.0f) return shape;
        shape.axis = longest == size.x ? Vector3(1.0f, 0.0f, 0.0f) : longest == size.y ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(0.0f, 0.0f, 1.0f);
        shape.length = longest;
        shape.scale = std::max(WorldScale(object), 0.001f);
        return shape;
    }

    float LengthNow(::Component* object, const ItemShape& shape) { return std::clamp(shape.length * WorldScale(object) / shape.scale, 0.05f, 1.5f); }

    void NoColliders(::Component* object) {
        ::GameObject* holder = object->GetGameObject();
        auto* colliders = holder ? holder->GetComponentsInChildren(::Collider::GetType()) : nullptr;
        if (!colliders) return;
        for (::Component* component : colliders->ToVector()) {
            auto* collider = reinterpret_cast<::Collider*>(component);
            if (collider && collider->Alive() && collider->GetEnabled()) collider->SetEnabled(false);
        }
    }

    void Steer(::Rigidbody* body, Vector3 position, Quaternion rotation) {
        static BNM::Method<void> move = ::Rigidbody::GetClass().GetMethod("set_position", 1);
        static BNM::Method<void> turn = ::Rigidbody::GetClass().GetMethod("set_rotation", 1);
        body->SetUseGravity(false);
        if (!body->GetIsKinematic()) {
            body->SetVelocity(Vector3(0.0f, 0.0f, 0.0f));
            body->SetIsKinematic(true);
        }
        if (move.IsValid()) move[body](position);
        else body->GetTransform()->SetPosition(position);
        if (turn.IsValid()) turn[body](rotation);
        else body->GetTransform()->SetRotation(rotation);
    }
}
