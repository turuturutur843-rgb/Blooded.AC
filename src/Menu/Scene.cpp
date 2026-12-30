#include "Scene.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace BloodedVR::Scene {
    namespace {
        using BNM::IL2CPP::Il2CppObject;
        using BNM::Structures::Mono::Array;
        using BNM::Structures::Unity::Color;
        using BNM::Structures::Unity::Vector2;
        using Game::Pin;
        using Game::Ref;

        constexpr int kIgnoreRaycast = 2;
        constexpr int kTransparentQueue = 3000;
        constexpr int kRgba32 = 4;
        constexpr int kClamp = 1;
        constexpr int kTrilinear = 2;
        constexpr float kAlwaysInFront = 8.0f;

        BNM::Class Unity(const char* name) { return BNM::Class("UnityEngine", name); }

        [[noreturn]] void Missing(const char* what) { throw std::runtime_error(std::string("the game has no ") + what); }

        template <typename... Values>
        bool Call(const BNM::MethodBase& found, void* object, Values... values) {
            if (!found.IsValid()) return false;
            BNM::Method<void> method = found;
            method[object](values...);
            return true;
        }

        template <typename T>
        Array<T>* Copy(BNM::Class type, const std::vector<T>& values) {
            Array<T>* array = type.NewArray<T>(values.size());
            if (array && !values.empty()) array->CopyFrom(values);
            return array;
        }

        bool ColourSpaceLinear() {
            static const bool linear = [] {
                const auto get = reinterpret_cast<int (*)()>(BNM::GetExternMethod("UnityEngine.QualitySettings::get_activeColorSpace"));
                return !get || get() == 1;
            }();
            return linear;
        }

        Color Vertex(float r, float g, float b, float a) {
            return ColourSpaceLinear() ? Color(Pack::ToLinear(r), Pack::ToLinear(g), Pack::ToLinear(b), a) : Color(r, g, b, a);
        }

        ::GameObject* CreateObject(const std::string& name) {
            auto* object = reinterpret_cast<::GameObject*>(Unity("GameObject").CreateNewObjectParameters(BNM::CreateMonoString(name)));
            if (!object || !object->Alive() || !object->GetTransform()) Missing("game object constructor");
            return object;
        }

        ::Shader* FirstShader(std::initializer_list<const char*> names) {
            for (const char* name : names) {
                ::Shader* shader = ::Shader::Find(name);
                if (shader && shader->Alive()) return shader;
            }
            Missing("usable shader");
        }

        ::Material* CreateMaterial(::Shader* shader) {
            static const BNM::Class type = Unity("Material");
            static const BNM::MethodBase constructor = type.GetMethod(".ctor", {"shader"});
            auto* material = reinterpret_cast<::Material*>(type.CreateNewInstance());
            if (!Call(constructor, material, shader)) Missing("material constructor");
            return material;
        }

        void SetTexture(::Material* material, void* texture) {
            static const BNM::MethodBase method = Unity("Material").GetMethod("set_mainTexture", 1);
            if (!Call(method, material, texture)) Missing("material texture setter");
        }

        void SetQueue(::Material* material, int queue) {
            static const BNM::MethodBase method = Unity("Material").GetMethod("set_renderQueue", 1);
            Call(method, material, queue);
        }

        std::vector<std::uint8_t> WithMipmaps(const Pack::Image& image) {
            std::vector<std::uint8_t> chain = image.pixels;
            int width = image.width;
            int height = image.height;
            std::size_t source = 0;
            while (width > 1 || height > 1) {
                const int nextWidth = std::max(width / 2, 1);
                const int nextHeight = std::max(height / 2, 1);
                const std::size_t target = chain.size();
                chain.resize(target + static_cast<std::size_t>(nextWidth) * nextHeight * 4);
                for (int y = 0; y < nextHeight; ++y) {
                    for (int x = 0; x < nextWidth; ++x) {
                        int sum[4] = {0, 0, 0, 0};
                        int plain[3] = {0, 0, 0};
                        for (int corner = 0; corner < 4; ++corner) {
                            const int fromX = std::min(x * 2 + corner % 2, width - 1);
                            const int fromY = std::min(y * 2 + corner / 2, height - 1);
                            const std::uint8_t* pixel = &chain[source + 4 * (static_cast<std::size_t>(fromY) * width + fromX)];
                            for (int c = 0; c < 3; ++c) {
                                sum[c] += pixel[c] * pixel[3];
                                plain[c] += pixel[c];
                            }
                            sum[3] += pixel[3];
                        }
                        std::uint8_t* out = &chain[target + 4 * (static_cast<std::size_t>(y) * nextWidth + x)];
                        for (int c = 0; c < 3; ++c) out[c] = static_cast<std::uint8_t>(sum[3] ? sum[c] / sum[3] : plain[c] / 4);
                        out[3] = static_cast<std::uint8_t>(sum[3] / 4);
                    }
                }
                source = target;
                width = nextWidth;
                height = nextHeight;
            }
            return chain;
        }

        void Upload(Il2CppObject* texture, std::vector<std::uint8_t>& data) {
            static const BNM::Class type = Unity("Texture2D");
            static const BNM::MethodBase fromPointer = type.GetMethod("LoadRawTextureData", 2);
            if (fromPointer.IsValid()) {
                Call(fromPointer, texture, static_cast<void*>(data.data()), static_cast<int>(data.size()));
                return;
            }
            const auto native = reinterpret_cast<bool (*)(BNM_INT_PTR, void*, std::uint64_t)>(
                    BNM::GetExternMethod("UnityEngine.Texture2D::LoadRawTextureDataImpl_Injected"));
            if (!native) Missing("texture upload");
            native(reinterpret_cast<BNM::UnityEngine::Object*>(texture)->m_CachedPtr, data.data(), data.size());
        }

        Il2CppObject* CreateTexture(const Pack::Image& image, bool clamp) {
            static const BNM::Class type = Unity("Texture2D");
            static const BNM::MethodBase constructor = type.GetMethod(".ctor", {"width", "height", "textureFormat", "mipChain"});
            static const BNM::MethodBase apply = type.GetMethod("Apply", 2);
            static const BNM::MethodBase wrap = Unity("Texture").GetMethod("set_wrapMode", 1);
            static const BNM::MethodBase filter = Unity("Texture").GetMethod("set_filterMode", 1);
            Il2CppObject* texture = type.CreateNewInstance();
            if (!Call(constructor, texture, image.width, image.height, kRgba32, true)) {
                static const BNM::MethodBase simple = type.GetMethod(".ctor", {"width", "height"});
                if (!Call(simple, texture, image.width, image.height)) Missing("texture constructor");
            }
            if (clamp) Call(wrap, texture, kClamp);
            Call(filter, texture, kTrilinear);
            std::vector<std::uint8_t> data = WithMipmaps(image);
            Upload(texture, data);
            if (!Call(apply, texture, false, false)) {
                static const BNM::MethodBase plain = type.GetMethod("Apply", 0);
                if (!Call(plain, texture)) Missing("texture apply");
            }
            return texture;
        }


        Il2CppObject* CreateImageTexture(const std::string& bytes) {
            static const BNM::Class textureType = Unity("Texture2D");
            static const BNM::MethodBase constructor = textureType.GetMethod(".ctor", {"width", "height"});
            static const BNM::Class byteType("System", "Byte");
            static BNM::Method<bool> loadImage = Unity("ImageConversion").GetMethod("LoadImage", 3);
            static const BNM::MethodBase wrap = Unity("Texture").GetMethod("set_wrapMode", 1);
            static const BNM::MethodBase filter = Unity("Texture").GetMethod("set_filterMode", 1);
            Il2CppObject* texture = textureType.CreateNewInstance();
            if (!Call(constructor, texture, 2, 2)) Missing("image texture constructor");
            auto* data = byteType.NewArray<std::uint8_t>(bytes.size());
            if (!data || bytes.empty()) Missing("image data");
            std::memcpy(data->GetData(), bytes.data(), bytes.size());
            if (!loadImage.IsValid() || !loadImage[static_cast<Il2CppObject*>(nullptr)](texture, data, false)) Missing("image decoder");
            Call(wrap, texture, kClamp);
            Call(filter, texture, kTrilinear);
            return texture;
        }

        BNM_INT_PTR Native(void* object) { return reinterpret_cast<BNM::UnityEngine::Object*>(object)->m_CachedPtr; }

        bool SetChannel(Il2CppObject* mesh, int channel, int size, void* values, int count) {
            using Setter = void (*)(BNM_INT_PTR, int, int, int, void*, int, int, int, int);
            static const auto set = reinterpret_cast<Setter>(BNM::GetExternMethod("UnityEngine.Mesh::SetArrayForChannelImpl_Injected"));
            constexpr int kFloat32 = 0;
            if (set) set(Native(mesh), channel, kFloat32, size, values, count, 0, count, 0);
            return set != nullptr;
        }

        bool SetIndices(Il2CppObject* mesh, void* values, int count) {
            using Setter = void (*)(BNM_INT_PTR, int, int, int, void*, int, int, bool, int);
            static const auto set = reinterpret_cast<Setter>(BNM::GetExternMethod("UnityEngine.Mesh::SetIndicesImpl_Injected"));
            constexpr int kTriangles = 0;
            constexpr int kInt32 = 1;
            if (set) set(Native(mesh), 0, kTriangles, kInt32, values, 0, count, true, 0);
            return set != nullptr;
        }

        bool SetFilterMesh(void* filter, void* mesh) {
            static const auto set = reinterpret_cast<void (*)(BNM_INT_PTR, BNM_INT_PTR)>(BNM::GetExternMethod("UnityEngine.MeshFilter::set_sharedMesh_Injected"));
            if (set) set(Native(filter), Native(mesh));
            return set != nullptr;
        }

        void SetColours(Il2CppObject* mesh, Array<Color>* colours) {
            static const BNM::Class type = Unity("Mesh");
            static const BNM::MethodBase precise = type.GetMethod("set_colors", 1);
            static const BNM::MethodBase packed = type.GetMethod("set_colors32", 1);
            if (Call(precise, mesh, colours)) return;
            const int count = static_cast<int>(colours->GetSize());
            if (packed.IsValid()) {
                std::vector<std::uint32_t> bytes;
                for (int i = 0; i < count; ++i) {
                    const Color& colour = colours->GetData()[i];
                    std::uint32_t value = 0;
                    int shift = 0;
                    for (const float part : {colour.r, colour.g, colour.b, colour.a}) {
                        value |= static_cast<std::uint32_t>(std::lround(std::clamp(part, 0.0f, 1.0f) * 255.0f)) << shift;
                        shift += 8;
                    }
                    bytes.push_back(value);
                }
                Call(packed, mesh, Copy(Unity("Color32"), bytes));
                return;
            }
            if (!SetChannel(mesh, 3, 4, colours, count)) Missing("mesh color setter");
        }

        void PushMesh(Il2CppObject* mesh, Array<Vector3>* positions, Array<Vector2>* uvs, Array<Color>* colours, Array<int>* triangles) {
            static const BNM::Class type = Unity("Mesh");
            static const BNM::MethodBase clear = type.GetMethod("Clear", 0);
            static const BNM::MethodBase clearKeep = type.GetMethod("Clear", 1);
            static const BNM::MethodBase setVertices = type.GetMethod("set_vertices", 1);
            static const BNM::MethodBase setUvs = type.GetMethod("set_uv", 1);
            static const BNM::MethodBase setTriangles = type.GetMethod("set_triangles", 1);
            static const BNM::MethodBase bounds = type.GetMethod("RecalculateBounds", 0);
            if (!Call(clear, mesh)) Call(clearKeep, mesh, false);
            const int count = static_cast<int>(positions->GetSize());
            if (!Call(setVertices, mesh, positions) && !SetChannel(mesh, 0, 3, positions, count)) Missing("mesh vertex setter");
            if (!Call(setUvs, mesh, uvs) && !SetChannel(mesh, 4, 2, uvs, count)) Missing("mesh uv setter");
            SetColours(mesh, colours);
            if (!Call(setTriangles, mesh, triangles) && !SetIndices(mesh, triangles, static_cast<int>(triangles->GetSize()))) Missing("mesh triangle setter");
            Call(bounds, mesh);
        }

        Il2CppObject* Atlas() {
            static Pin texture;
            auto* known = static_cast<BNM::UnityEngine::Object*>(texture.Get());
            if (!known || !known->Alive()) texture.Set(CreateTexture(Pack::LoadFont().atlas, true));
            return static_cast<Il2CppObject*>(texture.Get());
        }

        Il2CppObject* CreateMesh() {
            static const BNM::Class type = Unity("Mesh");
            static const BNM::MethodBase constructor = type.GetMethod(".ctor", 0);
            Il2CppObject* mesh = type.CreateNewInstance();
            if (!Call(constructor, mesh)) Missing("mesh constructor");
            return mesh;
        }

        ::Renderer* AddRenderer(::GameObject* object, void* mesh, ::Material* material) {
            static const BNM::Class filterType = Unity("MeshFilter");
            static const BNM::MethodBase shared = filterType.GetMethod("set_sharedMesh", 1);
            static const BNM::MethodBase own = filterType.GetMethod("set_mesh", 1);
            static const BNM::MethodBase setMaterial = Unity("Renderer").GetMethod("set_sharedMaterial", 1);
            static const BNM::MethodBase shadows = Unity("Renderer").GetMethod("set_shadowCastingMode", 1);
            static const BNM::MethodBase receive = Unity("Renderer").GetMethod("set_receiveShadows", 1);
            ::Component* filter = object->AddComponent(filterType.GetMonoType());
            if (!filter) Missing("mesh filter");
            if (!Call(shared, filter, mesh) && !Call(own, filter, mesh) && !SetFilterMesh(filter, mesh)) Missing("mesh filter setter");
            auto* renderer = reinterpret_cast<::Renderer*>(object->AddComponent(::MeshRenderer::GetType()));
            if (!renderer) Missing("mesh renderer");
            if (!Call(setMaterial, renderer, material)) renderer->SetMaterial(material);
            Call(shadows, renderer, 0);
            Call(receive, renderer, false);
            return renderer;
        }

        ::Transform* TrackedHand(bool left) {
            static const bool known = Game::HasField("GorillaLocomotion", "leftHandTransform") && Game::HasField("GorillaLocomotion", "rightHandTransform");
            ::Transform* hand = known ? Game::player->Part(left ? "leftHandTransform" : "rightHandTransform") : nullptr;
            return hand && hand->Alive() ? hand : nullptr;
        }

        ::Transform* HandTransform(bool left) {
            static const EngineCall<bool()> shown("GameObject", "get_activeInHierarchy");
            ::Transform* hand = left ? Game::player->LeftHand() : Game::player->RightHand();
            ::Transform* tracked = TrackedHand(left);
            return tracked && !(hand && hand->Alive() && shown(hand->GetGameObject())) ? tracked : hand;
        }

        ::Transform* RigPart(bool known, const char* field) {
            ::Transform* part = known ? Game::player->Part(field) : nullptr;
            return part && part->Alive() ? part : Game::player->GetTransform();
        }

        ::Transform* ViewRoot() {
            static const bool known = Game::HasField("GorillaLocomotion", "viewRoot");
            return RigPart(known, "viewRoot");
        }

        ::Transform* BodyRoot() {
            static const bool known = Game::HasField("GorillaLocomotion", "bodyRoot");
            return RigPart(known, "bodyRoot");
        }

        Pose Read(::Transform* transform) {
            static const BNM::MethodBase lossy = ::Transform::GetClass().GetMethod("get_lossyScale", 0);
            Pose pose{transform->GetPosition(), transform->GetRotation(), 1.0f};
            if (lossy.IsValid()) {
                BNM::Method<Vector3> method = lossy;
                pose.scale = std::fabs(method[transform]().x);
            }
            return pose;
        }

        void Remove(Pin& pin) {
            auto* object = static_cast<BNM::UnityEngine::Object*>(pin.Get());
            if (object && object->Alive()) ::GameObject::Destroy(object);
            pin.Set(nullptr);
        }
    }

    bool Linear() { return ColourSpaceLinear(); }

    Pose HandPose(bool left) {
        Pose pose = Read(HandTransform(left));
        if (::Transform* tracked = TrackedHand(left)) {
            const Pose real = Read(tracked);
            pose.rotation = real.rotation;
            pose.scale = real.scale;
        }
        return pose;
    }

    Pose BodyPose() { return Read(Game::player->Body()->GetTransform()); }

    Pose RigPose() { return Read(ViewRoot()); }
    Pose RigHead() { return RigPose().Local(Read(Game::player->Head())); }

    Pose RigHand(bool left) {
        ::Transform* tracked = TrackedHand(left);
        return Read(tracked ? BodyRoot() : ViewRoot()).Local(Read(tracked ? tracked : HandTransform(left)));
    }

    void Vibrate(bool left, float strength, float seconds) {
        if (strength > 0.0f) XRInput::SendHapticImpulse(left ? Controller::CLeft : Controller::CRight, strength, seconds);
    }

    void Disconnect() {
        Runtime::Post([] {
            const BNM::Class type = Game::Find("NetworkSessionManager");
            const auto managers = type.IsValid() ? Game::Objects(type) : std::vector<Game::UnityObject*>{};
            if (managers.empty()) {
                Runtime::Notify("Disconnect", "You are not in a room");
                return;
            }
            const BNM::MethodBase command = type.GetMethod("ShutdownCommand", 0);
            const BNM::MethodBase execute = Game::Find("App").GetMethod("ExecuteCommand", 2);
            if (command.IsValid() && execute.IsValid()) {
                BNM::Method<Il2CppObject*> create = command;
                BNM::Method<Il2CppObject*> run = execute;
                run(create[managers.front()](), false);
                return;
            }
            if (!Call(type.GetMethod("Shutdown", 0), managers.front())) Runtime::Notify("Disconnect", "Not in this game version");
        });
    }

    struct Holder::Body {
        Ref<::GameObject> object;
        Ref<::Transform> transform;
        Ref<::Renderer> renderer;
        Vector3 position{0, 0, 0};
        Quaternion rotation{0, 0, 0, 1};
        float scale = 1.0f;
        float size = 1.0f;
        float grip = 1.0f;
        ::Transform* hand = nullptr;
        bool left = false;
        bool active = true;
        bool placed = false;
    };

    Holder::Holder(bool sphere) : body(std::make_unique<Body>()) {
        ::GameObject* object = sphere ? Game::Primitive(::PrimitiveType::Sphere, {0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1}, Color(1, 1, 1, 1), false)
                                      : CreateObject("BloodedVRMenu");
        object->SetLayer(kIgnoreRaycast);
        body->object.Set(object);
        body->transform.Set(object->GetTransform());
        if (sphere) body->renderer.Set(reinterpret_cast<::Renderer*>(object->GetComponent(::Renderer::GetType())));
    }

    Holder::~Holder() { body->object.Destroy(); }

    bool Holder::Alive() const { return body->object.Get() != nullptr; }

    void Holder::Attach(bool left) {
        body->hand = HandTransform(left);
        body->left = left;
        body->transform.Get()->SetParent(body->hand, false);
        body->scale = -1.0f;
        body->placed = false;
    }

    void Holder::AttachView() {
        body->transform.Get()->SetParent(ViewRoot(), false);
        body->hand = nullptr;
        body->scale = -1.0f;
        body->placed = false;
    }

    void Holder::Detach() {
        body->transform.Get()->SetParent(static_cast<::Transform*>(nullptr), true);
        body->hand = nullptr;
        body->scale = body->size;
        body->placed = false;
    }

    void Holder::SetLocal(Vector3 position, Quaternion rotation) {
        if (body->hand) {
            if (body->hand != HandTransform(body->left)) Attach(body->left);
            ::Transform* tracked = TrackedHand(body->left);
            const Grip grip = tracked && tracked != body->hand ? Grip::Between(Read(body->hand), Read(tracked)) : Grip();
            position = grip.Place(position);
            rotation = grip.turn * rotation;
            body->grip = grip.size;
            SetScale(body->size);
        }
        const Quaternion& old = body->rotation;
        const bool same = old.x == rotation.x && old.y == rotation.y && old.z == rotation.z && old.w == rotation.w;
        if (body->placed && same && body->position == position) return;
        body->placed = true;
        body->position = position;
        body->rotation = rotation;
        body->transform.Get()->SetLocalPosition(position);
        body->transform.Get()->SetLocalRotation(rotation);
    }

    void Holder::SetScale(float scale) {
        body->size = scale;
        if (body->hand) scale *= body->grip;
        if (body->scale == scale) return;
        body->scale = scale;
        body->transform.Get()->SetLocalScale({scale, scale, scale});
    }

    void Holder::SetWorld(Vector3 position, Quaternion rotation) {
        body->transform.Get()->SetPosition(position);
        body->transform.Get()->SetRotation(rotation);
    }

    void Holder::SetActive(bool active) {
        if (body->active == active) return;
        body->active = active;
        body->object.Get()->SetActive(active);
    }

    void Holder::SetColour(const std::array<float, 3>& colour) {
        ::Renderer* renderer = body->renderer.Get();
        ::Material* material = renderer ? renderer->GetMaterial() : nullptr;
        if (material) material->SetColor(Color(colour[0], colour[1], colour[2], 1.0f));
    }

    Pose Holder::World() const { return Read(body->transform.Get()); }

    struct Surface::Body {
        Ref<::GameObject> object;
        Ref<::Transform> transform;
        Pin mesh;
        Pin material;
        Pin texture;
        Pin positions;
        Pin uvs;
        Pin colours;
        Pin triangles;
        std::size_t vertexRoom = 0;
        std::size_t indexRoom = 0;
        Canvas::Mesh last;
        bool drawn = false;
        bool active = true;
        bool placed = false;
        Vector3 position{0, 0, 0};
        Quaternion rotation{0, 0, 0, 1};
        Vector3 scale{1, 1, 1};
    };

    bool SolidShapes() { return false; }

    Surface::Surface(Holder& parent, Depth depth, int layer) : Surface(parent, false) {
        static_cast<void>(depth);
        static_cast<void>(layer);
    }

    Surface::Surface(Holder& parent, bool throughWalls, int layer) : Surface(parent, throughWalls) {
        static_cast<void>(layer);
    }

    Surface::Surface(Holder& parent, bool throughWalls) : body(std::make_unique<Body>()) {
        try {
            static const BNM::MethodBase setNumber = Unity("Material").GetMethod("SetFloat", {"name", "value"});
            const bool seeThrough = throughWalls && setNumber.IsValid();
            ::Shader* shader = seeThrough ? FirstShader({"UI/Default", "GUI/Text Shader", "Sprites/Default"}) : FirstShader({"Sprites/Default", "UI/Default"});
            ::Material* material = CreateMaterial(shader);
            body->material.Set(material);
            if (seeThrough) Call(setNumber, material, BNM::CreateMonoString("unity_GUIZTestMode"), kAlwaysInFront);
            SetTexture(material, Atlas());
            static int order = 0;
            order = (order + 1) % 64;
            SetQueue(material, kTransparentQueue + 1 + order);
            body->mesh.Set(CreateMesh());
            ::GameObject* object = CreateObject("BloodedVRSurface");
            body->object.Set(object);
            body->transform.Set(object->GetTransform());
            object->SetLayer(kIgnoreRaycast);
            object->GetTransform()->SetParent(parent.body->transform.Get(), false);
            AddRenderer(object, body->mesh.Get(), material);
        } catch (...) {
            body->object.Destroy();
            Remove(body->mesh);
            Remove(body->material);
            throw;
        }
    }

    Surface::~Surface() {
        body->object.Destroy();
        Remove(body->mesh);
        Remove(body->material);
        Remove(body->texture);
    }

    bool Surface::Alive() const {
        auto* mesh = static_cast<BNM::UnityEngine::Object*>(body->mesh.Get());
        return body->object.Get() != nullptr && mesh && mesh->Alive();
    }

    void Surface::SetLocal(Vector3 position, Quaternion rotation, Vector3 scale) {
        const Quaternion& old = body->rotation;
        const bool same = old.x == rotation.x && old.y == rotation.y && old.z == rotation.z && old.w == rotation.w;
        if (body->placed && same && body->position == position && body->scale == scale) return;
        body->placed = true;
        body->position = position;
        body->rotation = rotation;
        body->scale = scale;
        ::Transform* transform = body->transform.Get();
        transform->SetLocalPosition(position);
        transform->SetLocalRotation(rotation);
        transform->SetLocalScale(scale);
    }

    void Surface::SetActive(bool active) {
        if (body->active == active) return;
        body->active = active;
        body->object.Get()->SetActive(active);
    }

    void Surface::SetImage(const std::string& bytes) {
        if (bytes.empty()) return;
        Il2CppObject* texture = CreateImageTexture(bytes);
        body->texture.Set(texture);
        SetTexture(static_cast<::Material*>(body->material.Get()), texture);
        body->drawn = false;
    }

    void Surface::Draw(const Canvas::Mesh& mesh) {
        if (body->drawn && mesh == body->last) return;
        body->last = mesh;
        body->drawn = true;
        const std::size_t vertices = mesh.positions.size() / 3;
        const std::size_t indices = mesh.triangles.size();
        if (vertices > body->vertexRoom || !body->positions.Get()) {
            const std::size_t room = Canvas::VertexRoom(vertices);
            body->positions.Set(Unity("Vector3").NewArray<Vector3>(room));
            body->uvs.Set(Unity("Vector2").NewArray<Vector2>(room));
            body->colours.Set(Unity("Color").NewArray<Color>(room));
            body->vertexRoom = room;
        }
        if (indices > body->indexRoom || !body->triangles.Get()) {
            static const BNM::Class integer("System", "Int32");
            const std::size_t room = Canvas::IndexRoom(indices);
            body->triangles.Set(integer.NewArray<int>(room));
            body->indexRoom = room;
        }
        auto* positions = static_cast<Array<Vector3>*>(body->positions.Get());
        auto* uvs = static_cast<Array<Vector2>*>(body->uvs.Get());
        auto* colours = static_cast<Array<Color>*>(body->colours.Get());
        auto* triangles = static_cast<Array<int>*>(body->triangles.Get());
        if (!positions || !uvs || !colours || !triangles) Missing("array memory");
        const std::size_t spare = body->vertexRoom - vertices;
        if (vertices) std::memcpy(positions->GetData(), mesh.positions.data(), vertices * sizeof(Vector3));
        std::memset(positions->GetData() + vertices, 0, spare * sizeof(Vector3));
        if (vertices) std::memcpy(uvs->GetData(), mesh.uvs.data(), vertices * sizeof(Vector2));
        std::memset(uvs->GetData() + vertices, 0, spare * sizeof(Vector2));
        for (std::size_t i = 0; i < vertices; ++i) {
            const float* c = &mesh.colours[i * 4];
            colours->GetData()[i] = Vertex(c[0], c[1], c[2], c[3]);
        }
        std::memset(static_cast<void*>(colours->GetData() + vertices), 0, spare * sizeof(Color));
        if (indices) std::memcpy(triangles->GetData(), mesh.triangles.data(), indices * sizeof(int));
        std::memset(triangles->GetData() + indices, 0, (body->indexRoom - indices) * sizeof(int));
        PushMesh(static_cast<Il2CppObject*>(body->mesh.Get()), positions, uvs, colours, triangles);
    }
}
