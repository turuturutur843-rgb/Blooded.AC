#include <bloodedvr_plugin.hpp>

#include <cstdio>

BLOODEDVR_PLUGIN("Hand Lasers", "1.0", "BloodedVR") {
    bloodedvr::Choice color("Laser Color", {"Blue", "Pink", "Green"});
    bloodedvr::Number range("Laser Range", 50, 5, 200, 5);
    bloodedvr::Switch distance("Show Distance", true);

    bloodedvr::Toggle("Hand Lasers", "Lasers from both hands that show how far things are").OnTick([=] {
        const bloodedvr::Color colors[] = {{0.4f, 0.55f, 1.0f}, {1.0f, 0.4f, 0.7f}, {0.4f, 1.0f, 0.5f}};
        const bloodedvr::Color picked = colors[color.Picked()];
        for (const bool left : {true, false}) {
            const bloodedvr::Pose hand = bloodedvr::Hand(left);
            const bloodedvr::Vec3 forward = bloodedvr::Forward(hand);
            const auto hit = bloodedvr::Raycast(hand.position, forward, range);
            const bloodedvr::Vec3 end = hit ? hit->point : hand.position + forward * range;
            bloodedvr::Beam(hand.position, end, 0.01f, picked);
            if (!hit || !distance) continue;
            char text[24];
            std::snprintf(text, sizeof text, "%.1f m", hit->distance);
            bloodedvr::Label(text, end + bloodedvr::Vec3{0.0f, 0.12f, 0.0f}, 0.05f + hit->distance * 0.02f, picked);
        }
    });
}
