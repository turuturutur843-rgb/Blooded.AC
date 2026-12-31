#include "Stage.hpp"
#include "Core.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>

namespace BloodedVR {
    using namespace Game;
    using BNM::Structures::Mono::Array;
    using BNM::Structures::Unity::Vector4;

    namespace {
        constexpr float kRadians = 0.01745329f;

        BNM::Class Engine(const char* name) { return BNM::Class("UnityEngine", name); }

        BNM::Method<Il2CppObject*>& Opener() {
            static BNM::Method<Il2CppObject*> method = Engine("AssetBundle").GetMethod("LoadFromFileAsync", 1);
            return method;
        }

        BNM::Method<Il2CppObject*>& Loader() {
            static BNM::Method<Il2CppObject*> method = Engine("AssetBundle").GetMethod("LoadAssetAsync", 2);
            return method;
        }

        BNM::Method<::AssetBundle*>& Opened() {
            static BNM::Method<::AssetBundle*> method = Engine("AssetBundleCreateRequest").GetMethod("get_assetBundle", 0);
            return method;
        }

        BNM::Method<UnityObject*>& Loaded() {
            static BNM::Method<UnityObject*> method = Engine("AssetBundleRequest").GetMethod("get_asset", 0);
            return method;
        }

        BNM::Method<Array<BNM::Types::byte>*>& Bytes() {
            static BNM::Method<Array<BNM::Types::byte>*> method = Engine("TextAsset").GetMethod("get_bytes", 0);
            return method;
        }

        bool Done(const Pin& request) {
            static BNM::Method<bool> method = Engine("AsyncOperation").GetMethod("get_isDone", 0);
            return request.Get() && method[request.Get()]();
        }

        void SetGlobal(int id, const Vector4& value) {
            static BNM::Method<void> method = Engine("Shader").GetMethod("SetGlobalVector", {"nameID", "value"});
            method(id, value);
        }

        int Id(const char* name) {
            static BNM::Method<int> method = Engine("Shader").GetMethod("PropertyToID", 1);
            return method(BNM::CreateMonoString(name));
        }

        template <typename T>
        std::vector<T*> Children(::GameObject* made, BNM::MonoType* type, Pin& held) {
            static BNM::Method<Array<T*>*> method = ::GameObject::GetClass().GetMethod("GetComponentsInChildren", {"type", "includeInactive"});
            Array<T*>* found = method[made](type, true);
            held.Set(found);
            if (!found) return {};
            const auto list = found->ToVector();
            return {list.begin(), list.end()};
        }

        void SetShape(::SkinnedMeshRenderer* face, int shape, float weight) {
            static const EngineCall<void(int, float)> set("SkinnedMeshRenderer", "SetBlendShapeWeight");
            set(face, shape, weight);
        }

        void Close(::AssetBundle* bundle) {
            static BNM::Method<void> method = Engine("AssetBundle").GetMethod("Unload", 1);
            if (bundle && bundle->Alive()) method[bundle](true);
        }
    }

    bool Stage::Supported() { return Opener().IsValid() && Loader().IsValid() && Opened().IsValid() && Loaded().IsValid() && Bytes().IsValid(); }

    Stage::Stage(const std::filesystem::path& file) { opening.Set(Opener()(BNM::CreateMonoString(file.string()))); }

    Stage::~Stage() {
        try {
            if (times) Light(0.0f, false, 0.0f);
            if (::GameObject* made = root.Get()) made->SetActive(false);
            root.Destroy();
            if (!bundle.Get() && opening.Get()) bundle.Set(Opened()[opening.Get()]());
            Close(bundle.Get());
        } catch (...) {
            Runtime::Notify("Blooded.AC", "The event scenery could not be cleared, restart the game");
        }
    }

    bool Stage::Load() {
        if (times) return true;
        if (!bundle.Get()) {
            if (!Done(opening)) return false;
            ::AssetBundle* opened = Opened()[opening.Get()]();
            if (!opened || !opened->Alive()) throw std::runtime_error("The concert file could not be opened");
            bundle.Set(opened);
            loading.Set(Loader()[opened](BNM::CreateMonoString("show"), ::GameObject::GetType()));
            reading.Set(Loader()[opened](BNM::CreateMonoString("timeline"), Engine("TextAsset").GetMonoType()));
            return false;
        }
        if (!Done(loading) || !Done(reading)) return false;
        Build();
        return true;
    }

    void Stage::Build() {
        UnityObject* original = Loaded()[loading.Get()]();
        UnityObject* text = Loaded()[reading.Get()]();
        if (!original || !original->Alive() || !text || !text->Alive()) throw std::runtime_error("The concert file is damaged");
        Array<BNM::Types::byte>* bytes = Bytes()[text]();
        auto next = std::make_unique<Timeline>(std::string(reinterpret_cast<const char*>(bytes->GetData()), static_cast<std::size_t>(bytes->GetSize())));
        auto* made = reinterpret_cast<::GameObject*>(::GameObject::Instantiate(original));
        root.Set(made);
        ::GameObject::DontDestroyOnLoad(made);
        CheckShaders(made);
        FindSky(made);
        nodes = Children<::Transform>(made, ::Transform::GetType(), held);
        std::uint32_t names = Timeline::kNoNames;
        for (std::size_t i = 1; i < nodes.size(); ++i) {
            const std::string name = nodes[i]->GetName();
            names = Timeline::AddName(names, name);
            if (name.size() != 5 || !name.starts_with("floe")) continue;
            Floe& floe = floes[static_cast<std::size_t>(std::clamp(name[4] - '0', 0, kFloes - 1))];
            floe.place = nodes[i];
            floe.height = nodes[i]->GetLocalPosition().y;
            floe.object.Set(nodes[i]->GetGameObject());
            floe.on = floe.object.Get()->GetActiveSelf();
        }
        if (static_cast<int>(nodes.size()) != next->nodes || names != next->names) throw std::runtime_error("The concert file is damaged");
        for (const Timeline::Span& span : next->spans) parts[span.node].spans.push_back(span);
        for (auto& [node, part] : parts) {
            part.object.Set(nodes[node]->GetGameObject());
            part.on = part.object.Get()->GetActiveSelf();
        }
        for (const Timeline::Track& track : next->tracks) {
            if (track.kind != Timeline::kShape || faces.contains(track.node)) continue;
            faces[track.node].Set(reinterpret_cast<::SkinnedMeshRenderer*>(nodes[track.node]->GetComponent(::SkinnedMeshRenderer::GetMonoType())));
        }
        times = std::move(next);
        Light(0.0f, false, 0.0f);
    }

    void Stage::CheckShaders(::GameObject* made) {
        static const EngineCall<::Material*()> material("Renderer", "get_sharedMaterial");
        static const EngineCall<bool()> usable("Shader", "get_isSupported");
        Pin renderers;
        std::set<::Shader*> checked;
        for (::Renderer* renderer : Children<::Renderer>(made, ::Renderer::GetType(), renderers)) {
            ::Material* painted = material(renderer);
            ::Shader* shader = painted && painted->Alive() ? painted->GetShader() : nullptr;
            if (!checked.insert(shader).second) continue;
            if (!shader || !usable(shader)) throw std::runtime_error("This headset can't show the concert");
        }
    }

    // The New Year sky dome is drawn at the Background queue without writing depth, so the game's own skybox painted
    // over it (normal sky, nothing but black below the horizon). Draw it after the skybox instead.
    void Stage::FindSky(::GameObject* made) {
        constexpr int kAfterSkybox = 2999;
        static const EngineCall<::Material*()> material("Renderer", "get_sharedMaterial");
        static const EngineCall<void(int)> setQueue("Material", "set_renderQueue");
        Pin renderers;
        for (::Renderer* renderer : Children<::Renderer>(made, ::Renderer::GetType(), renderers)) {
            ::Material* painted = material(renderer);
            ::Shader* shader = painted && painted->Alive() ? painted->GetShader() : nullptr;
            if (!shader || shader->GetName() != "Blooded/NewYearSky") continue;
            setQueue(painted, kAfterSkybox);
            sky = renderer->GetTransform();
            skyObject.Set(sky->GetGameObject());
        }
    }

    void Stage::Fit(Vector3 eye, float farClip) {
        ::GameObject* dome = skyObject.Get();
        if (!sky || !dome) return;
        // keep the dome inside the camera's far plane and centred on the eyes
        const float size = farClip > 1.0f ? std::clamp(farClip * 0.9f, 8.0f, 700.0f) : 700.0f;
        if (std::fabs(size - skyScale) > 0.5f) {
            skyScale = size;
            sky->SetLocalScale({size, size, size});
        }
        sky->SetPosition(eye);
    }

    void Stage::Switch(Part& part, bool on) {
        ::GameObject* object = part.object.Get();
        if (part.on == on || !object) return;
        part.on = on;
        object->SetActive(on);
    }

    void Stage::Wake() { for (auto& [node, part] : parts) Switch(part, true); }

    void Stage::Pose(float time) {
        if (!root.Get()) throw std::runtime_error("The game removed the scenery");
        for (auto& [node, part] : parts) {
            Switch(part, std::any_of(part.spans.begin(), part.spans.end(), [time](const Timeline::Span& span) { return time >= span.from && time < span.to; }));
        }
        for (const Timeline::Track& track : times->tracks) {
            const auto [x, y, z, w] = times->Sample(track, time);
            if (track.kind == Timeline::kPlace) nodes[track.node]->SetLocalPosition({x, y, z});
            else if (track.kind == Timeline::kSize) nodes[track.node]->SetLocalScale({x, x, x});
            else if (track.kind == Timeline::kShape) SetShape(faces[track.node].Get(), track.slot, x);
            else nodes[track.node]->SetLocalRotation({x, y, z, w});
        }
    }

    void Stage::Place(Vector3 next, float yaw) {
        static const int shown = Id("_SillyStage");
        static const int legacy = Id("_BloodedVRStage");
        if (placed && next == centre && yaw == turn) return;
        placed = true;
        centre = next;
        turn = yaw;
        ::Transform* place = nodes[0];
        place->SetPosition(centre);
        place->SetRotation(Scene::Euler(0.0f, yaw, 0.0f));
        const Vector4 value{std::sin(yaw * kRadians), std::cos(yaw * kRadians), 0.0f, 0.0f};
        SetGlobal(shown, value);
        SetGlobal(legacy, value);
    }

    void Stage::Float(int index, std::optional<Vector3> place) {
        constexpr float kStep = 0.012f;
        Floe& floe = floes[static_cast<std::size_t>(index)];
        ::GameObject* object = floe.object.Get();
        if (!object) return;
        if (floe.on != place.has_value()) {
            floe.on = place.has_value();
            object->SetActive(floe.on);
        }
        if (!place) return;
        const Vector3 away = *place - centre;
        const float sine = std::sin(turn * kRadians);
        const float cosine = std::cos(turn * kRadians);
        floe.place->SetLocalPosition({away.x * cosine - away.z * sine, floe.height - kStep * static_cast<float>(index), away.x * sine + away.z * cosine});
    }

    void Stage::Light(float time, bool visible, float flash) {
        static const int shown = Id("_SillyShow");
        static const int legacy = Id("_BloodedVRShow");
        const Vector4 value{time, visible ? 1.0f : 0.0f, Scene::Linear() ? 1.0f : 0.0f, flash};
        SetGlobal(shown, value);
        SetGlobal(legacy, value);
        // the sky shader paints black while the show is hidden, so keep the dome off until it is needed
        if (::GameObject* dome = skyObject.Get()) {
            const bool wanted = visible || flash > 0.001f;
            if (wanted != skyOn) {
                skyOn = wanted;
                dome->SetActive(wanted);
            }
        }
    }
}
