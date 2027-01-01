#include "MapHide.hpp"
#include "Core.hpp"
#include "Hook.hpp"
#include "Others.hpp"

#include <algorithm>
#include <initializer_list>
#include <string>

namespace BloodedVR {
    using namespace Game;

    namespace {
        constexpr int kMenuLayer = 2;
        constexpr double kStepTime = 0.0012;
        constexpr float kNear = 4.0f;

        constexpr std::uint32_t Layers(std::initializer_list<int> list) {
            std::uint32_t mask = 0;
            for (const int layer : list) mask |= 1u << layer;
            return mask;
        }

        constexpr std::uint32_t kOnlyMap = Layers({4, 7, 13, 15, 16, 19, 20, 21, 22, 23, 26, 27, 30, 31});

        bool drawsHidden = false;
        void (*oldRocks)(void*, void*) = nullptr;
        void (*oldPlants)(void*, void*) = nullptr;
        void (*oldCorn)(void*, void*, Vector3, void*) = nullptr;

        void NewRocks(void* self, void* method) { if (!drawsHidden) oldRocks(self, method); }
        void NewPlants(void* self, void* method) { if (!drawsHidden) oldPlants(self, method); }
        void NewCorn(void* self, void* camera, Vector3 place, void* method) { if (!drawsHidden) oldCorn(self, camera, place, method); }

        int SceneCount() {
            static BNM::Method<int> method = BNM::Class("UnityEngine.SceneManagement", "SceneManager").GetMethod("get_sceneCount", 0);
            return method.IsValid() ? method() : 0;
        }

        ::Transform* Root(::Component* object) {
            static const EngineCall<::Transform*()> root("Transform", "get_root");
            return root(object->GetTransform());
        }

        ::Transform* Parent(::Component* object) { return static_cast<::Transform*>(object->GetTransform()->GetParent()); }

        bool Within(::Component* object, BNM::MonoType* type) {
            ::Component* found = type ? object->GetComponentInParent(type, true) : nullptr;
            return found && found->Alive();
        }

        BNM::MonoType* TypeOf(BNM::Class type) { return type.IsValid() ? type.GetMonoType() : nullptr; }

        BNM::MonoType* ActorType() {
            static const BNM::Class type("AnimalCompany.Monsters", "Monster", BNM::Image("AnimalCompany.dll"));
            return TypeOf(type);
        }

        bool Someone(::Component* object) {
            static BNM::MonoType* const kinds[] = {TypeOf(NetPlayer::Type()), TypeOf(Find("MobController")), ActorType(), TypeOf(Find("MomBossController")), TypeOf(Find("GorillaLocomotion"))};
            return std::any_of(std::begin(kinds), std::end(kinds), [object](BNM::MonoType* kind) { return Within(object, kind); });
        }

        bool Holdable(::Component* object) {
            static BNM::MonoType* const kind = TypeOf(Find("GrabbableObject"));
            return Within(object, kind);
        }

        bool FromMenu(::Component* object) { return !Parent(object) && object->GetName().starts_with("BloodedVR"); }

        std::uint32_t LightLayers(::Renderer* renderer) {
            static const EngineCall<std::uint32_t()> get("Renderer", "get_renderingLayerMask");
            return get(renderer);
        }

        void SetLightLayers(::Renderer* renderer, std::uint32_t layers) {
            static const EngineCall<void(std::uint32_t)> set("Renderer", "set_renderingLayerMask");
            set(renderer, layers);
        }

        int SeenLayers(::Camera* camera) {
            static const EngineCall<int()> get("Camera", "get_cullingMask");
            return get(camera);
        }

        void SetSeenLayers(::Camera* camera, int layers) {
            static const EngineCall<void(int)> set("Camera", "set_cullingMask");
            set(camera, layers);
        }

        bool Culls(::Camera* camera) {
            static const EngineCall<bool()> get("Camera", "get_useOcclusionCulling");
            return get(camera);
        }

        int WithMap(int layers, int before) {
            constexpr int kMap = static_cast<int>(kOnlyMap);
            return (layers & ~kMap) | ((layers | before) & kMap);
        }

        void SetCulls(::Camera* camera, bool on) {
            static const EngineCall<void(bool)> set("Camera", "set_useOcclusionCulling");
            set(camera, on);
        }
    }

    void MapHide::InstallHooks() {
        Hook("VoxelChunkGroupImposterManager", "Draw", 0, NewRocks, oldRocks);
        Hook("GPUDrawerRenderer", "Draw", 0, NewPlants, oldPlants);
        Hook("CornField", "Render", 2, NewCorn, oldCorn);
    }

    MapHide::~MapHide() {
        try {
            Show();
        } catch (...) {
            drawsHidden = false;
        }
    }

    void MapHide::Take(BNM::MonoType* type, bool canvas) {
        auto* found = ::GameObject::FindObjectsOfType(type, false);
        if (!found) return;
        held.emplace_back().Set(found);
        for (auto* object : found->ToVector()) {
            if (object && known.insert(object).second) pending.push_back({reinterpret_cast<::Component*>(object), canvas});
        }
    }

    void MapHide::Look() {
        scenes = SceneCount();
        again = 0.0;
        Take(::Renderer::GetType(), false);
        Take(::Canvas::GetType(), true);
    }

    void MapHide::Sort(const Found& found) {
        ::Component* object = found.object;
        if (!object->Alive()) return;
        const int layer = object->GetGameObject()->GetLayer();
        if (layer == kMenuLayer || (kOnlyMap >> layer & 1u) != 0) return;
        ::Camera* main = ::Camera::GetMain();
        ::Transform* root = Root(object);
        ::GameObject* scenery = spared.Get();
        if (scenery && root->GetGameObject() == scenery) return;
        if (root == Root(player) || (main && root == Root(main)) || FromMenu(object) || Someone(object)) return;
        const bool holdable = Holdable(object);
        if (found.canvas) {
            auto* canvas = reinterpret_cast<::Canvas*>(object);
            if (holdable || !canvas->GetEnabled()) return;
            canvases.push_back(canvas);
            if (hidden) canvas->SetEnabled(false);
            return;
        }
        auto* renderer = reinterpret_cast<::Renderer*>(object);
        const Thing thing{renderer, LightLayers(renderer)};
        if (thing.layers == 0) return;
        if (holdable) {
            items.push_back({thing, renderer->GetTransform()->GetPosition()});
            if (hidden) Check(items.back());
        } else {
            things.push_back(thing);
            if (hidden) Put(things.back(), true);
        }
    }

    void MapHide::Put(Thing& thing, bool gone) {
        if (thing.gone == gone || !thing.renderer->Alive()) return;
        thing.gone = gone;
        SetLightLayers(thing.renderer, gone ? 0 : thing.layers);
    }

    void MapHide::Check(Item& item) {
        constexpr float kStill = 0.05f;
        if (!item.thing.renderer->Alive()) return;
        const Vector3 at = item.thing.renderer->GetTransform()->GetPosition();
        const bool moves = Vector3::Distance(at, item.at) > kStill;
        item.at = at;
        const bool near = Vector3::Distance(at, player->Head()->GetPosition()) < kNear || Others::Nearest(at) < kNear;
        Put(item.thing, !near && !moves);
    }

    void MapHide::Step() {
        const double now = Runtime::Now();
        if (count.Due(0.5) && again == 0.0 && SceneCount() != scenes) again = now + 1.0;
        if (again > 0.0 && now >= again) Look();
        while (next < pending.size() && Runtime::Now() < now + kStepTime) Sort(pending[next++]);
        if (next == pending.size()) {
            pending.clear();
            next = 0;
            ready = true;
        }
        if (hidden) Keep();
    }

    void MapHide::Hide() {
        hidden = true;
        drawsHidden = true;
        Blind();
        for (Thing& thing : things) Put(thing, true);
        for (Item& item : items) Check(item);
        for (::Canvas* canvas : canvases) if (canvas->Alive()) canvas->SetEnabled(false);
    }

    void MapHide::Show() {
        drawsHidden = false;
        if (!hidden) return;
        hidden = false;
        See();
        for (Thing& thing : things) Put(thing, false);
        for (Item& item : items) Put(item.thing, false);
        for (::Canvas* canvas : canvases) if (canvas->Alive()) canvas->SetEnabled(true);
    }

    void MapHide::Keep() {
        constexpr std::size_t kItemsAStep = 8;
        Blind();
        for (std::size_t i = 0; i < std::min(kItemsAStep, items.size()); ++i) Check(items[turn++ % items.size()]);
    }

    void MapHide::Blind() {
        ::Camera* main = ::Camera::GetMain();
        if (!main || !main->Alive()) return;
        const bool fresh = main != camera.Get();
        if (fresh) {
            See();
            camera.Set(main);
            culls = Culls(main);
            if (culls) SetCulls(main, false);
        }
        const int now = SeenLayers(main);
        if (!fresh && now == blind) return;
        seen = fresh ? now : WithMap(now, seen);
        blind = seen & ~static_cast<int>(kOnlyMap);
        SetSeenLayers(main, blind);
    }

    void MapHide::See() {
        ::Camera* before = camera.Get();
        camera.Set(nullptr);
        if (!before) return;
        SetSeenLayers(before, WithMap(SeenLayers(before), seen));
        if (culls) SetCulls(before, true);
    }
}
