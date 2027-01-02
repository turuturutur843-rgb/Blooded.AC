#include "Bundle.hpp"
#include "Core.hpp"

#include <set>
#include <stdexcept>
#include <utility>

namespace BloodedVR {
    using namespace Game;
    using BNM::Structures::Mono::Array;
    using BNM::Structures::Unity::Vector4;

    namespace {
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

        void Close(::AssetBundle* bundle) {
            static BNM::Method<void> method = Engine("AssetBundle").GetMethod("Unload", 1);
            if (bundle && bundle->Alive()) method[bundle](true);
        }

        UnityObject* Asset(const Pin& request) {
            UnityObject* found = Loaded()[request.Get()]();
            if (!found || !found->Alive()) throw std::runtime_error("The event file is damaged");
            return found;
        }
    }

    bool Bundle::Supported() { return Opener().IsValid() && Loader().IsValid() && Opened().IsValid() && Loaded().IsValid() && Bytes().IsValid(); }

    Bundle::Bundle(const std::filesystem::path& file, std::string words) : words(std::move(words)) { opening.Set(Opener()(BNM::CreateMonoString(file.string()))); }

    Bundle::~Bundle() {
        try {
            if (!bundle.Get() && opening.Get()) bundle.Set(Opened()[opening.Get()]());
            Close(bundle.Get());
        } catch (...) {
            Runtime::Notify("Event", "The scenery could not be cleared, restart the game");
        }
    }

    bool Bundle::Load() {
        if (bundle.Get()) return Done(loading) && Done(reading);
        if (!Done(opening)) return false;
        ::AssetBundle* opened = Opened()[opening.Get()]();
        if (!opened || !opened->Alive()) throw std::runtime_error("The event file could not be opened");
        bundle.Set(opened);
        loading.Set(Loader()[opened](BNM::CreateMonoString("show"), ::GameObject::GetType()));
        reading.Set(Loader()[opened](BNM::CreateMonoString(words), Engine("TextAsset").GetMonoType()));
        return false;
    }

    std::string Bundle::Words() const {
        Array<BNM::Types::byte>* bytes = Bytes()[Asset(reading)]();
        return {reinterpret_cast<const char*>(bytes->GetData()), static_cast<std::size_t>(bytes->GetSize())};
    }

    ::GameObject* Bundle::Make() const {
        auto* made = reinterpret_cast<::GameObject*>(::GameObject::Instantiate(Asset(loading)));
        ::GameObject::DontDestroyOnLoad(made);
        return made;
    }

    void Bundle::Check(::GameObject* made) {
        static const EngineCall<::Material*()> material("Renderer", "get_sharedMaterial");
        static const EngineCall<bool()> usable("Shader", "get_isSupported");
        Pin renderers;
        std::set<::Shader*> checked;
        for (::Renderer* renderer : Children<::Renderer>(made, ::Renderer::GetType(), renderers)) {
            ::Material* painted = material(renderer);
            ::Shader* shader = painted && painted->Alive() ? painted->GetShader() : nullptr;
            if (!checked.insert(shader).second) continue;
            if (!shader || !usable(shader)) throw std::runtime_error("This headset can't show the event");
        }
    }

    int Shaders::Id(const char* name) {
        static BNM::Method<int> method = Engine("Shader").GetMethod("PropertyToID", 1);
        return method(BNM::CreateMonoString(name));
    }

    void Shaders::Set(int id, const Vector4& value) {
        static BNM::Method<void> method = Engine("Shader").GetMethod("SetGlobalVector", {"nameID", "value"});
        method(id, value);
    }
}
