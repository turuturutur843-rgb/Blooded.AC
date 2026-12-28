#include <bloodedvr_plugin.hpp>

BLOODEDVR_PLUGIN("My First Plugin", "1.0", "Your Name") {
    bloodedvr::Number power("Jump Power", 6, 1, 20, 1);
    bloodedvr::Switch buzz("Vibrate On Jump", true);

    bloodedvr::Toggle("Super Jump", "Press A to jump, also in the air").OnTick([=] {
        if (!bloodedvr::Pressed(bloodedvr::A)) return;
        bloodedvr::Vec3 velocity = bloodedvr::Velocity();
        velocity.y = power;
        bloodedvr::SetVelocity(velocity);
        if (buzz) bloodedvr::Vibrate(false);
    });

    bloodedvr::Toggle("Float", "Hold the right grip to float in place").OnTick([] {
        if (bloodedvr::Held(bloodedvr::RightGrip)) bloodedvr::SetVelocity({0, 0, 0});
    });

    bloodedvr::AddButton("Throw A Banana", "Throws a banana where your right hand points", [] {
        const bloodedvr::Pose hand = bloodedvr::RightHand();
        const bloodedvr::Vec3 forward = bloodedvr::Forward(hand);
        if (!bloodedvr::SpawnItem("item_banana", hand.position + forward * 0.4f, forward * 10.0f)) bloodedvr::Notify("Join a room first");
    });
}
