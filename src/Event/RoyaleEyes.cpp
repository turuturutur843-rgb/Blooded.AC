#include "RoyaleEyes.hpp"
#include "Core.hpp"

namespace BloodedVR::Royale {
    using namespace Game;

    namespace {
        constexpr float kFar = 900.0f;
        const Color kDay(0.74f, 0.77f, 0.84f, 1.0f);

        const EngineCall<bool()>& GetCulling() {
            static const EngineCall<bool()> call("Camera", "get_useOcclusionCulling");
            return call;
        }

        const EngineCall<void(bool)>& SetCulling() {
            static const EngineCall<void(bool)> call("Camera", "set_useOcclusionCulling");
            return call;
        }

        const EngineStatic<float()>& GetFog() {
            static const EngineStatic<float()> call("RenderSettings", "get_fogDensity");
            return call;
        }

        const EngineStatic<void(float)>& SetFog() {
            static const EngineStatic<void(float)> call("RenderSettings", "set_fogDensity");
            return call;
        }

        BNM::Method<Color>& GetLight() {
            static BNM::Method<Color> method = BNM::Class("UnityEngine", "RenderSettings").GetMethod("get_ambientLight", 0);
            return method;
        }

        BNM::Method<void>& SetLight() {
            static BNM::Method<void> method = BNM::Class("UnityEngine", "RenderSettings").GetMethod("set_ambientLight", 1);
            return method;
        }

        bool Lights() { return GetLight().IsValid() && SetLight().IsValid(); }
    }

    Eyes::Eyes() {
        camera.Set(::Camera::GetMain());
        if (::Camera* seen = camera.Get()) {
            far = seen->GetFarClipPlane();
            culling = GetCulling()(seen);
        }
        fog = GetFog()();
        if (Lights()) light = GetLight()();
        Keep();
    }

    Eyes::~Eyes() {
        if (::Camera* seen = camera.Get()) {
            seen->SetFarClipPlane(far);
            SetCulling()(seen, culling);
        }
        SetFog()(fog);
        if (Lights()) SetLight()(light);
    }

    void Eyes::Keep() {
        constexpr double kGap = 0.5;
        const double now = Runtime::Now();
        if (now < next) return;
        next = now + kGap;
        if (::Camera* seen = camera.Get()) {
            seen->SetFarClipPlane(kFar);
            SetCulling()(seen, false);
        }
        SetFog()(0.0f);
        if (Lights()) SetLight()(kDay);
    }
}
