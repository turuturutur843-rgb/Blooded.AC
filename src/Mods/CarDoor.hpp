#pragma once

#include "Scene.hpp"

#include <string>

namespace BloodedVR {
    class CarDoor {
    public:
        struct Exit {
            float left = -1.2f;
            float right = 1.85f;
            float tall = 0.7f;
        };

        bool Inside() const { return at == At::Inside; }
        bool Outside() const { return at == At::Outside; }
        bool Moving() const { return at == At::Leaving || at == At::Entering; }
        const Scene::Pose& Car() const { return car; }
        float Yaw() const;
        bool Near() const;

        bool Leave(const Scene::Pose& seat, const Exit& exit);
        void Enter();
        bool Step();
        void Reset() { at = At::Inside; }

        static Exit For(int kind, float tall);

    private:
        enum class At { Inside, Leaving, Outside, Entering };

        void Ask(Scene::Vector3 place);

        At at = At::Inside;
        Scene::Pose car;
        Scene::Vector3 target{0, 0, 0};
        Scene::Vector3 asked{0, 0, 0};
        double nextTry = 0.0;
        int tries = 0;
    };
}
