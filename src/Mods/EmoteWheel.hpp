#pragma once

#include "Scene.hpp"

#include <array>
#include <memory>
#include <string>

namespace BloodedVR {
    class EmoteWheel {
    public:
        static constexpr int kSlots = 8;

        explicit EmoteWheel(const std::array<float, 3>& colour, std::string nothing = "Stop");

        bool Alive() const { return holder.Alive() && surface->Alive(); }
        void SetActive(bool active) { holder.SetActive(active); }
        void SetPlace(Scene::Vector3 position, Scene::Quaternion rotation, float scale);
        void SetPage(const std::string& title, const std::array<std::string, kSlots>& names);
        void Select(int slot);

    private:
        void Paint();

        Scene::Holder holder;
        std::unique_ptr<Scene::Surface> surface;
        Canvas::Mesh mesh;
        Canvas::Colour bright;
        std::array<std::string, kSlots> names;
        std::string nothing;
        std::string title;
        int selected = -1;
    };
}
