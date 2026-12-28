#include <bloodedvr_plugin.hpp>

#include <cstdio>

BLOODEDVR_PLUGIN("Friend Finder", "1.0", "BloodedVR") {
    bloodedvr::Toggle("Friend Finder", "Shows the closest player over your left hand and points at them").OnTick([] {
        const bloodedvr::Pose hand = bloodedvr::LeftHand();
        const bloodedvr::Vec3 above = hand.position + bloodedvr::Vec3{0.0f, 0.15f, 0.0f};
        const auto players = bloodedvr::Players();
        if (players.empty()) {
            bloodedvr::Label("Nobody is here", above, 0.05f);
            return;
        }
        const bloodedvr::Player* closest = &players.front();
        for (const bloodedvr::Player& player : players) {
            if (player.distance < closest->distance) closest = &player;
        }
        char text[96];
        std::snprintf(text, sizeof text, "%s %.0f m", closest->name, closest->distance);
        bloodedvr::Label(text, above, 0.05f, {0.6f, 0.9f, 1.0f});
        const bloodedvr::Vec3 way = closest->position - hand.position;
        const float length = bloodedvr::Length(way);
        if (length > 0.5f) bloodedvr::Beam(hand.position, hand.position + way * (0.3f / length), 0.01f, {0.6f, 0.9f, 1.0f});
    });
}
