#include <bloodedvr_plugin.hpp>

#include <cmath>

BLOODEDVR_PLUGIN("Item Fountain", "1.0", "BloodedVR") {
    static double next = 0.0;
    static float angle = 0.0f;
    static bloodedvr::Vec3 center{0, 0, 0};

    bloodedvr::Choice item("Fountain Item", {"Apple", "Banana"});
    bloodedvr::Number speed("Items Per Second", 3, 1, 8, 1);

    bloodedvr::Toggle("Item Fountain", "Items spray out of the floor in front of you")
            .OnEnable([] {
                const bloodedvr::Pose head = bloodedvr::Head();
                bloodedvr::Vec3 forward = bloodedvr::Forward(head);
                forward.y = 0.0f;
                const float length = bloodedvr::Length(forward);
                if (length > 0.01f) forward = forward * (1.0f / length);
                center = head.position + forward * 2.0f;
                const auto floor = bloodedvr::Raycast(center, {0, -1, 0}, 10.0f);
                if (floor) center = floor->point + bloodedvr::Vec3{0.0f, 0.3f, 0.0f};
            })
            .OnTick([=] {
                if (bloodedvr::Now() < next) return;
                next = bloodedvr::Now() + 1.0 / speed;
                angle += 2.4f;
                const char* items[] = {"item_apple", "item_banana"};
                bloodedvr::SpawnItem(items[item.Picked()], center, {std::cos(angle) * 1.5f, 6.0f, std::sin(angle) * 1.5f});
            });
}
