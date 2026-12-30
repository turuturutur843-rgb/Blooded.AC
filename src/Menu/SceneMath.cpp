#include "Scene.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Scene {

    Quaternion Euler(float x, float y, float z) {
        constexpr float kHalf = 3.14159265f / 360.0f;
        const Quaternion pitch(std::sin(x * kHalf), 0.0f, 0.0f, std::cos(x * kHalf));
        const Quaternion yaw(0.0f, std::sin(y * kHalf), 0.0f, std::cos(y * kHalf));
        const Quaternion roll(0.0f, 0.0f, std::sin(z * kHalf), std::cos(z * kHalf));
        return yaw * pitch * roll;
    }

    Vector3 Turn(Quaternion q, Vector3 v) {
        const Vector3 axis(q.x, q.y, q.z);
        const Vector3 twist = Vector3::Cross(axis, v) * 2.0f;
        return v + twist * q.w + Vector3::Cross(axis, twist);
    }

    Pose Pose::Local(const Pose& world) const {
        const Quaternion back(-rotation.x, -rotation.y, -rotation.z, rotation.w);
        const float size = scale > 0.0001f ? scale : 1.0f;
        return {Turn(back, world.position - position) * (1.0f / size), back * world.rotation, world.scale / size};
    }

    Grip Grip::Between(const Pose& seen, const Pose& tracked) {
        constexpr float kSame = 0.999999f;
        Grip grip;
        const Quaternion turn = Quaternion(-seen.rotation.x, -seen.rotation.y, -seen.rotation.z, seen.rotation.w) * tracked.rotation;
        if (std::fabs(turn.w) < kSame) grip.turn = turn;
        const float size = seen.scale > 0.0001f ? tracked.scale / seen.scale : 1.0f;
        if (std::fabs(size - 1.0f) > 0.01f) grip.size = size;
        return grip;
    }

    Quaternion Look(Vector3 forward) {
        constexpr float kDegrees = 180.0f / 3.14159265f;
        const float flat = std::sqrt(forward.x * forward.x + forward.z * forward.z);
        return Euler(-std::atan2(forward.y, flat) * kDegrees, std::atan2(forward.x, forward.z) * kDegrees, 0.0f);
    }

    Quaternion Blend(Quaternion a, Quaternion b, float t) {
        const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -1.0f : 1.0f;
        const Quaternion q(a.x + (b.x * side - a.x) * t, a.y + (b.y * side - a.y) * t, a.z + (b.z * side - a.z) * t, a.w + (b.w * side - a.w) * t);
        const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        return {q.x / length, q.y / length, q.z / length, q.w / length};
    }

    Matrix Matrix::From(Vector3 position, Quaternion rotation, Vector3 scale) {
        Matrix matrix;
        matrix.x = Turn(rotation, {scale.x, 0, 0});
        matrix.y = Turn(rotation, {0, scale.y, 0});
        matrix.z = Turn(rotation, {0, 0, scale.z});
        matrix.origin = position;
        return matrix;
    }

    Matrix Matrix::operator*(const Matrix& child) const {
        const auto direction = [this](Vector3 v) { return x * v.x + y * v.y + z * v.z; };
        Matrix matrix;
        matrix.x = direction(child.x);
        matrix.y = direction(child.y);
        matrix.z = direction(child.z);
        matrix.origin = Point(child.origin);
        return matrix;
    }

    bool Matrix::Inside(Vector3 world, Vector3& local) const {
        const auto dot = [](Vector3 a, Vector3 b) {
            return static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y + static_cast<double>(a.z) * b.z;
        };
        const double volume = dot(x, Vector3::Cross(y, z));
        if (std::fabs(volume) < 1e-24) return false;
        const Vector3 offset = world - origin;
        local.x = static_cast<float>(dot(offset, Vector3::Cross(y, z)) / volume);
        local.y = static_cast<float>(dot(offset, Vector3::Cross(z, x)) / volume);
        local.z = static_cast<float>(dot(offset, Vector3::Cross(x, y)) / volume);
        return true;
    }

}
