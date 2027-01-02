#include "RoyaleKit.hpp"
#include "Core.hpp"

#include <algorithm>
#include <stdexcept>

namespace BloodedVR::Royale {
    using namespace Game;

    namespace {
        constexpr std::size_t kVoices = 4;

        struct Bounds {
            Vector3 centre;
            Vector3 extents;
        };

        Il2CppObject* Block() {
            static Pin block;
            if (!block.Get()) block.Set(BNM::Class("UnityEngine", "MaterialPropertyBlock").CreateNewObjectParameters());
            return static_cast<Il2CppObject*>(block.Get());
        }
    }

    ::GameObject* NewObject(const std::string& name) {
        auto* made = reinterpret_cast<::GameObject*>(BNM::Class("UnityEngine", "GameObject").CreateNewObjectParameters(BNM::CreateMonoString(name)));
        if (!made || !made->Alive()) throw std::runtime_error("The game could not make an object");
        return made;
    }

    std::optional<RaycastHit> Wall(Vector3 from, Vector3 way, float reach) {
        constexpr int kGround = 1;
        RaycastHit hit;
        if (reach <= 0.0f || !Raycast(from, way, hit, reach, kGround)) return std::nullopt;
        return hit;
    }

    bool Clear(Vector3 from, Vector3 to) {
        constexpr float kTouching = 0.02f;
        const Vector3 way = to - from;
        const float far = way.magnitude();
        return far < kTouching || !Wall(from, way * (1.0f / far), far - kTouching);
    }

    std::optional<float> Floor(Vector3 from, float reach) {
        const std::optional<RaycastHit> hit = Wall(from, {0.0f, -1.0f, 0.0f}, reach);
        if (!hit) return std::nullopt;
        return hit->point.y;
    }

    void Piece::Set(::GameObject* made) {
        Clear();
        object.Set(made);
        place.Set(made ? made->GetTransform() : nullptr);
        paint.Set(made ? reinterpret_cast<::Renderer*>(made->GetComponent(::Renderer::GetType())) : nullptr);
        on = made && made->GetActiveSelf();
        solid = true;
    }

    void Piece::Show(bool next) {
        ::GameObject* made = object.Get();
        if (on == next || !made) return;
        on = next;
        made->SetActive(next);
    }

    void Piece::Hang(::Transform* parent, const Scene::Pose& pose) {
        ::Transform* mine = place.Get();
        if (!mine) return;
        mine->SetParent(parent, false);
        mine->SetLocalPosition(pose.position);
        mine->SetLocalRotation(pose.rotation);
        mine->SetLocalScale({pose.scale, pose.scale, pose.scale});
    }

    void Piece::Put(Vector3 position, Quaternion rotation) {
        static const BNM::MethodBase together = ::Transform::GetClass().GetMethod("SetPositionAndRotation", 2);
        ::Transform* mine = place.Get();
        if (!mine) return;
        if (together.IsValid()) {
            BNM::Method<void> method = together;
            method[mine](position, rotation);
            return;
        }
        mine->SetPosition(position);
        mine->SetRotation(rotation);
    }

    void Piece::PutLocal(Vector3 position, Quaternion rotation) {
        ::Transform* mine = place.Get();
        if (!mine) return;
        mine->SetLocalPosition(position);
        mine->SetLocalRotation(rotation);
    }

    void Piece::Size(Vector3 scale) {
        if (::Transform* mine = place.Get()) mine->SetLocalScale(scale);
    }

    void Piece::Dye(const Color& colour) {
        static BNM::Method<void> set = BNM::Class("UnityEngine", "MaterialPropertyBlock").GetMethod("SetColor", {"nameID", "value"});
        static const EngineCall<void(Il2CppObject*)> apply("Renderer", "SetPropertyBlock");
        static const int id = Shaders::Id("_Color");
        ::Renderer* renderer = paint.Get();
        if (!renderer || !set.IsValid()) return;
        set[Block()](id, colour);
        apply(renderer, Block());
    }

    void Piece::Solid(bool next) {
        static const EngineCall<void(bool)> set("Collider", "set_enabled");
        ::GameObject* made = object.Get();
        if (solid == next || !made) return;
        solid = next;
        if (::Component* wall = made->GetComponent(::Collider::GetType())) set(wall, next);
    }

    Scene::Pose Piece::World() const {
        static BNM::Method<Vector3> lossy = ::Transform::GetClass().GetMethod("get_lossyScale", 0);
        ::Transform* mine = place.Get();
        if (!mine) return {};
        return {mine->GetPosition(), mine->GetRotation(), lossy.IsValid() ? lossy[mine]().x : 1.0f};
    }

    Kit::Kit(const std::filesystem::path& scenery) : bundle(scenery, "field") {}

    Kit::~Kit() {
        sounds.clear();
        if (::GameObject* made = root.Get()) made->SetActive(false);
        root.Destroy();
    }

    bool Kit::Load() {
        if (root.Get()) return true;
        if (!bundle.Load()) return false;
        ::GameObject* made = bundle.Make();
        root.Set(made);
        top.Set(made->GetTransform());
        Bundle::Check(made);
        for (const std::string& name : Names("kit/sounds")) sounds[name].original.Set(Find("kit/sounds/" + name)->GetGameObject());
        return true;
    }

    ::Transform* Kit::Find(const std::string& path) const {
        static BNM::Method<::Transform*> find = ::Transform::GetClass().GetMethod("Find", {"n"});
        ::Transform* start = top.Get();
        if (!start) throw std::runtime_error("The game removed the map");
        return find[start](BNM::CreateMonoString(path));
    }

    void Kit::Move(Vector3 place) {
        if (::Transform* start = top.Get()) start->SetPosition(place);
    }

    std::vector<std::string> Kit::Names(const std::string& path) const {
        static BNM::Method<int> count = ::Transform::GetClass().GetMethod("get_childCount", 0);
        static BNM::Method<::Transform*> child = ::Transform::GetClass().GetMethod("GetChild", 1);
        std::vector<std::string> names;
        ::Transform* shelf = Find(path);
        const int most = shelf ? count[shelf]() : 0;
        for (int i = 0; i < most; ++i) names.push_back(child[shelf](i)->GetName());
        return names;
    }

    bool Kit::Take(Piece& piece, const std::string& path) const {
        ::Transform* found = Find(path);
        if (found) piece.Set(found->GetGameObject());
        return found != nullptr;
    }

    void Kit::Lift(const std::string& path) const {
        if (::Transform* found = Find(path)) found->SetParent(top.Get(), true);
    }

    void Kit::Copy(Piece& piece, const std::string& path) const {
        ::Transform* found = Find("kit/" + path);
        if (!found) throw std::runtime_error("The event file is damaged");
        piece.Set(reinterpret_cast<::GameObject*>(::GameObject::Instantiate(found->GetGameObject(), top.Get(), false)));
    }

    Vector3 Kit::Middle(const std::string& path) const {
        static const EngineCall<Il2CppObject*()> shape("MeshFilter", "get_sharedMesh");
        static BNM::Method<Bounds> bounds = BNM::Class("UnityEngine", "Mesh").GetMethod("get_bounds", 0);
        static BNM::MonoType* type = BNM::Class("UnityEngine", "MeshFilter").GetMonoType();
        ::Transform* found = Find(path);
        ::Component* filter = found ? found->GetComponent(type) : nullptr;
        Il2CppObject* mesh = filter ? shape(filter) : nullptr;
        return mesh && bounds.IsValid() ? bounds[mesh]().centre : Vector3(0, 0, 0);
    }

    bool Kit::Add(Sound& sound) {
        ::GameObject* original = sound.original.Get();
        if (!original) return false;
        Voice& voice = sound.voices.emplace_back();
        auto* made = reinterpret_cast<::GameObject*>(::GameObject::Instantiate(original, top.Get(), false));
        voice.object.Set(made);
        voice.place.Set(made->GetTransform());
        voice.source.Set(reinterpret_cast<::AudioSource*>(made->GetComponent(::AudioSource::GetType())));
        return true;
    }

    void Kit::Play(const std::string& name, Vector3 place, float volume, float pitch) {
        static const EngineCall<void(float)> tune("AudioSource", "set_pitch");
        const auto found = sounds.find(name);
        if (found == sounds.end()) return;
        Sound& sound = found->second;
        if (sound.voices.size() < kVoices && !Add(sound)) return;
        Voice& voice = sound.voices[sound.next++ % sound.voices.size()];
        ::AudioSource* source = voice.source.Get();
        ::Transform* spot = voice.place.Get();
        if (!source || !spot) return;
        spot->SetPosition(place);
        source->SetVolume(std::clamp(volume, 0.0f, 1.0f));
        tune(source, pitch);
        source->Play();
    }

    void Kit::Hum(const std::string& name, Vector3 place, float volume) {
        constexpr float kSilent = 0.01f;
        const auto found = sounds.find(name);
        if (found == sounds.end()) return;
        Sound& sound = found->second;
        if (sound.voices.empty() && (volume < kSilent || !Add(sound))) return;
        ::AudioSource* source = sound.voices.front().source.Get();
        ::Transform* spot = sound.voices.front().place.Get();
        if (!source || !spot) return;
        const bool playing = source->GetIsPlaying();
        if (volume < kSilent) {
            if (playing) source->Stop();
            return;
        }
        spot->SetPosition(place);
        source->SetVolume(std::min(volume, 1.0f));
        if (!playing) source->Play();
    }
}
