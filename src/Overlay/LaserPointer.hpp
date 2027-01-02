#pragma once

#include <array>
#include <cmath>
#include <cstddef>

class LaserPointer {
public:
    struct Ray {
        bool hit = false;
        float x = 0.0f;
        float y = 0.0f;
        float trigger = 0.0f;
    };

    struct Cursor {
        bool on = false;
        bool down = false;
        float x = 0.0f;
        float y = 0.0f;
        std::size_t hand = 1;
    };

    static constexpr int kNoHand = -1;

    Cursor Update(const Ray& left, const Ray& right, int menuHand, bool visible) {
        const std::array<const Ray*, 2> rays{&left, &right};
        std::array<bool, 2> fresh{};
        for (std::size_t i = 0; i < rays.size(); ++i) {
            const bool now = rays[i]->trigger > (squeezed_[i] ? kLetGo : kPress);
            fresh[i] = now && !squeezed_[i];
            squeezed_[i] = now;
        }
        const std::size_t before = cursor_.hand;
        const std::size_t other = 1 - before;
        if (menuHand != kNoHand) cursor_.hand = menuHand == 0 ? 1 : 0;
        else if (!cursor_.down && fresh[other] && rays[other]->hit) cursor_.hand = other;
        if (!visible || before != cursor_.hand) cursor_.down = false;

        const Ray& ray = *rays[cursor_.hand];
        if (!visible) {
            cursor_.on = false;
            return cursor_;
        }
        if (cursor_.down) {
            if (ray.hit && !moving_) moving_ = std::hypot(ray.x - cursor_.x, ray.y - cursor_.y) > kSteady;
            if (moving_ && ray.hit) Follow(ray);
            cursor_.down = squeezed_[cursor_.hand];
            cursor_.on = cursor_.down || ray.hit || !moving_;
            return cursor_;
        }
        cursor_.on = ray.hit;
        if (!ray.hit) return cursor_;
        Follow(ray);
        cursor_.down = fresh[cursor_.hand];
        moving_ = false;
        return cursor_;
    }

private:
    static constexpr float kPress = 0.6f;
    static constexpr float kLetGo = 0.4f;
    static constexpr float kSteady = 30.0f;

    void Follow(const Ray& ray) {
        cursor_.x = ray.x;
        cursor_.y = ray.y;
    }

    Cursor cursor_;
    std::array<bool, 2> squeezed_{};
    bool moving_ = false;
};
