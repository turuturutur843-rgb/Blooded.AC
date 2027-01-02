#pragma once

#include "CabinKit.hpp"
#include "CarBody.hpp"

namespace BloodedVR::CarBody {
    using namespace CarCabin;
    using CarCabin::Kind;

    struct Lines {
        float nose = 2.2f;
        float tail = -1.7f;
        float front = 1.5f;
        float rear = -1.1f;
        float radius = 0.29f;
        float tyre = 0.22f;
        float hood = 0.1f;
        float deck = 0.0f;
        float flare = 0.02f;
        float fender = 0.02f;
        float scoop = 0.0f;
        float round = 0.2f;
        int wing = 0;
        bool bed = false;
    };

    Lines LinesOf(int kind);

    class Coach {
    public:
        Coach(int kind, const Colour& accent, const Fit& fit);

        void Auto();
        void Cycle();
        void Craft();
        Outside Finished();

    private:
        using Point = std::function<Vec(float, float)>;

        struct Ring {
            float z = 0.0f;
            float half = 0.5f;
            float top = 0.0f;
            float bottom = -1.0f;
            float square = 4.0f;
        };

        static Frame Place(const Vec& at) { return {at, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; }
        static std::vector<float> Steps(float from, float to, int count);

        float Half(float z) const;
        float Crest(float z) const;
        float Shoulder(float z) const;
        float Bottom(float z) const;
        float Top(float x, float z) const;
        float Side(float y, float z) const;
        float Edge(float z) const;
        Vec Warp(Vec at) const;
        Vec Ahead(float x, float down) const;
        Vec Behind(float x, float down) const;
        std::vector<float> Stations(float from, float to) const;

        void Patch(int columns, int rows, const Finish& finish, const Point& at);
        void Pane(int columns, int rows, const Colour& tint, const Point& at);
        void Mark(const Frame& plane, const std::function<void(Painter&)>& draw);

        void Flanks();
        void Lids();
        void Faces();
        void Belly();
        void Wells();
        void House();
        void Windows();
        void Bed();
        void Lamps();
        void Rear();
        void Trims();
        void Spoiler();
        void Stripe(float centre, float half, const Finish& finish);
        void Wheel(float radius, float wide, const Finish& rim, int spokes);
        void Leg(float length, float radius);
        void Hull(const std::vector<Ring>& rings, const Finish& finish, bool lid);
        void Fin(const Vec& front, const Vec& back, const Vec& high, const Vec& low, float thick, const Finish& finish);
        void Airplane();
        void Fighter();
        void Chopped();

        const int kind;
        const Colour accent;
        const Fit fit;
        Skin skin;
        Room room;
        Lines lines;
        float ground = -1.0f;
        float sill = -0.87f;
        float middle = 0.315f;
        float wide = 0.875f;
        float arch = 0.34f;
        float deckAt = -1.14f;
        Clay body;
        Clay tyre;
        Mesh marks;
        Mesh windows;
        std::vector<Hub> hubs;
        bool legs = false;
    };
}
