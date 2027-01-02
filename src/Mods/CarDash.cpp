#include "CarDash.hpp"

namespace BloodedVR {
    using Scene::Quaternion;
    using Scene::Vector3;

    struct CarDash::Parts {
        Scene::Holder holder{false};
        Scene::Surface base{holder, false, 6};
        Scene::Surface readout{holder, false, 7};
        Scene::Surface needle{holder, false, 8};
        Scene::Surface spokes{holder, false, 9};
        Scene::Surface ring{holder, false, 10};
        Scene::Surface trim{holder, false, 11};
        Look look;
        CarShape::Dial dial;
        double painted = -10.0;
        double dialled = -10.0;
        bool outside = false;

        bool Alive() const {
            return holder.Alive() && base.Alive() && readout.Alive() && needle.Alive() && spokes.Alive() && ring.Alive() && trim.Alive();
        }
    };

    CarDash::CarDash() = default;
    CarDash::~CarDash() = default;

    void CarDash::Hide() { parts.reset(); }

    Scene::Pose CarDash::Wheel(const Scene::Pose& seat, float far, float low, float radius) {
        constexpr float kTilt = 25.0f;
        return {seat.World().Point({0.0f, -low, far}), seat.rotation * Scene::Euler(kTilt, 0.0f, 0.0f), seat.scale * radius};
    }

    void CarDash::Show(const Look& look, const CarModel::Place& place, const Scene::Pose& wheel, const Reading& reading, double now) {
        if (!parts || !parts->Alive()) {
            parts.reset();
            parts = std::make_unique<Parts>();
            parts->holder.AttachView();
            parts->needle.Draw(CarShape::Needle());
        }
        Parts& own = *parts;
        CarModel::Put(own.holder, own.outside, place, wheel);
        if (look != own.look && now - own.painted > 0.3) {
            own.look = look;
            own.painted = now;
            own.dialled = -10.0;
            own.base.Draw(CarShape::Base(look.accent, look.redline, look.gauge));
            own.ring.Draw(CarShape::Ring(look.yoke));
            own.spokes.Draw(CarShape::Spokes(look.accent, look.yoke));
            own.trim.Draw(CarShape::Trim(look.accent, look.yoke));
            own.needle.SetActive(look.gauge);
            own.readout.SetActive(look.gauge);
        }
        CarShape::Dial dial = reading.dial;
        dial.pitch = dial.bank = dial.heading = 0;
        if (own.look.gauge && (own.dialled < 0.0 || (dial != own.dial && now - own.dialled > 0.07))) {
            own.dial = dial;
            own.dialled = now;
            own.readout.Draw(CarShape::Readout(dial, own.look.accent));
        }
        const Quaternion turn = Scene::Euler(0.0f, 0.0f, -reading.angle);
        const Vector3 slid(0.0f, 0.0f, reading.slid);
        for (Scene::Surface* part : {&own.ring, &own.spokes, &own.trim}) part->SetLocal(slid, turn, {1, 1, 1});
        own.needle.SetLocal({0.0f, CarShape::kDialUp, CarShape::kDialBack - 0.01f}, Scene::Euler(0.0f, 0.0f, CarShape::NeedleTurn(reading.rpm, look.redline)), {1, 1, 1});
    }
}
