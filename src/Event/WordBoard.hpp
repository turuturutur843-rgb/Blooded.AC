#pragma once

#include "Lyrics.hpp"
#include "Scene.hpp"

#include <string>

namespace BloodedVR {
    class WordBoard {
    public:
        WordBoard(const std::string& words, float width);

        bool Alive() const { return holder.Alive() && surface.Alive(); }
        void Draw(Scene::Vector3 place, Scene::Quaternion facing, float time, bool visible, float seconds);

    private:
        void Paint(const Lyrics::Moment& moment);

        Lyrics lyrics;
        float unit;
        Scene::Holder holder{false};
        Scene::Surface surface{holder};
        Canvas::Mesh mesh;
        int line = -1;
        float alpha = 0.0f;
        float pop = 0.0f;
    };
}
