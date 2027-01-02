#include "CarBody.hpp"
#include "BodyKit.hpp"

namespace BloodedVR::CarBody {
    namespace {
        struct Extras {
            float raise = 0.0f;
            float under = 0.08f;
        };

        Extras Needs(int kind) {
            switch (kind) {
                case Truck: return {0.22f, 0.12f};
                case Bike:
                case Chopper: return {0.32f, 0.17f};
                case Plane: return {0.4f, 0.46f};
                case Jet: return {0.45f, 0.53f};
                case Copter: return {0.35f, 0.43f};
                default: return {0.05f, 0.1f};
            }
        }
    }

    Lines LinesOf(int kind) {
        Lines lines;
        switch (kind) {
            case Tuner:
                lines = {.nose = 2.16f, .tail = -1.66f, .front = 1.53f, .rear = -1.08f, .radius = 0.292f, .tyre = 0.21f, .hood = 0.1f, .flare = 0.035f, .fender = 0.012f, .round = 0.22f, .wing = 2};
                break;
            case Sport:
                lines = {.nose = 2.34f, .tail = -1.8f, .front = 1.6f, .rear = -1.12f, .radius = 0.295f, .tyre = 0.22f, .hood = 0.13f, .deck = -0.02f, .flare = 0.02f, .fender = 0.03f, .round = 0.34f, .wing = 1};
                break;
            case Muscle:
                lines = {.nose = 2.48f, .tail = -2.0f, .front = 1.68f, .rear = -1.18f, .radius = 0.295f, .tyre = 0.24f, .hood = 0.055f, .deck = 0.0f, .flare = 0.014f, .fender = 0.02f, .scoop = 0.04f, .round = 0.13f, .wing = 1};
                break;
            case Super:
                lines = {.nose = 2.12f, .tail = -1.84f, .front = 1.5f, .rear = -1.16f, .radius = 0.3f, .tyre = 0.27f, .hood = 0.2f, .deck = -0.01f, .flare = 0.05f, .fender = 0.045f, .round = 0.42f, .wing = 2};
                break;
            case Race:
                lines = {.nose = 2.3f, .tail = -1.86f, .front = 1.58f, .rear = -1.14f, .radius = 0.297f, .tyre = 0.28f, .hood = 0.15f, .deck = -0.02f, .flare = 0.065f, .fender = 0.035f, .round = 0.3f, .wing = 3};
                break;
            case Rally:
                lines = {.nose = 2.12f, .tail = -1.56f, .front = 1.52f, .rear = -1.04f, .radius = 0.3f, .tyre = 0.22f, .hood = 0.085f, .flare = 0.055f, .fender = 0.012f, .scoop = 0.03f, .round = 0.2f, .wing = 4};
                break;
            case Truck:
                lines = {.nose = 2.42f, .tail = -3.15f, .front = 1.66f, .rear = -2.05f, .radius = 0.31f, .tyre = 0.27f, .hood = 0.04f, .deck = 0.0f, .flare = 0.05f, .fender = 0.0f, .round = 0.1f, .wing = 0, .bed = true};
                break;
            default:
                lines = {.nose = 2.14f, .tail = -1.76f, .front = 1.54f, .rear = -1.1f, .radius = 0.3f, .tyre = 0.21f, .hood = 0.14f, .deck = 0.02f, .flare = 0.012f, .fender = 0.018f, .round = 0.36f, .wing = 1};
                break;
        }
        return lines;
    }

    float Raise(int kind) { return Needs(kind).raise; }
    float Under(int kind) { return Needs(kind).under; }

    Outside Build(int kind, const Canvas::Colour& accent, const CarCabin::Fit& fit) {
        Coach coach(kind, accent, fit);
        if (kind == Bike || kind == Chopper) coach.Cycle();
        else if (kind >= Plane) coach.Craft();
        else coach.Auto();
        return coach.Finished();
    }
}
