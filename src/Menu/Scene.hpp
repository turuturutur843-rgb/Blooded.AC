#pragma once

#include "Canvas.hpp"

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Quaternion.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <memory>
#include <string>
#include <vector>

namespace BloodedVR::Scene {
    using BNM::Structures::Unity::Quaternion;
    using BNM::Structures::Unity::Vector3;

    Quaternion Euler(float x, float y, float z);
    Quaternion Look(Vector3 forward);
    Quaternion Blend(Quaternion from, Quaternion to, float t);
    Vector3 Turn(Quaternion rotation, Vector3 vector);

    struct Matrix {
        Vector3 x{1, 0, 0};
        Vector3 y{0, 1, 0};
        Vector3 z{0, 0, 1};
        Vector3 origin{0, 0, 0};

        static Matrix From(Vector3 position, Quaternion rotation, Vector3 scale);
        Vector3 Point(Vector3 local) const { return x * local.x + y * local.y + z * local.z + origin; }
        Matrix operator*(const Matrix& child) const;
        bool Inside(Vector3 world, Vector3& local) const;
    };

    struct Pose {
        Vector3 position{0, 0, 0};
        Quaternion rotation{0, 0, 0, 1};
        float scale = 1.0f;

        Matrix World() const { return Matrix::From(position, rotation, {scale, scale, scale}); }
        Pose Local(const Pose& world) const;
    };

    struct Grip {
        Quaternion turn{0, 0, 0, 1};
        float size = 1.0f;

        static Grip Between(const Pose& seen, const Pose& tracked);
        Vector3 Place(Vector3 position) const { return Turn(turn, position) * size; }
    };

    bool Linear();
    Pose HandPose(bool left);
    Pose BodyPose();
    Pose RigPose();
    Pose RigHead();
    Pose RigHand(bool left);
    void Vibrate(bool left, float strength, float seconds);
    void Disconnect();

    class Holder {
    public:
        explicit Holder(bool sphere);
        ~Holder();
        Holder(const Holder&) = delete;
        Holder& operator=(const Holder&) = delete;

        bool Alive() const;
        void Attach(bool left);
        void AttachView();
        void Detach();
        void SetLocal(Vector3 position, Quaternion rotation);
        void SetScale(float scale);
        void SetWorld(Vector3 position, Quaternion rotation);
        void SetActive(bool active);
        void SetColour(const std::array<float, 3>& colour);
        Pose World() const;

        struct Body;
        std::unique_ptr<Body> body;
    };

    enum class Depth { Solid, Decal, Guard };

    bool SolidShapes();

    class Surface {
    public:
        explicit Surface(Holder& parent, bool throughWalls = false);
        Surface(Holder& parent, bool throughWalls, int layer);
        Surface(Holder& parent, Depth depth, int layer);
        ~Surface();
        Surface(const Surface&) = delete;
        Surface& operator=(const Surface&) = delete;

        bool Alive() const;
        void SetLocal(Vector3 position, Quaternion rotation, Vector3 scale);
        void SetActive(bool active);
        void SetImage(const std::string& bytes);
        void Draw(const Canvas::Mesh& mesh);

        struct Body;
        std::unique_ptr<Body> body;
    };
}
