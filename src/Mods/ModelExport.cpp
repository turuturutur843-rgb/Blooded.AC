#include "ModelExport.hpp"

#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"

#include <json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <android/log.h>

namespace BloodedVR::ModelExport {
    using namespace Game;
    using Json = nlohmann::json;

    namespace {
        JavaVM* javaVm = nullptr;
        jclass unityPlayerClass = nullptr;

        bool active = false;
        std::size_t nextItem = 0;
        int exported = 0;
        int skipped = 0;

        struct JniThread {
            JNIEnv* env = nullptr;
            bool attached = false;

            explicit JniThread(JavaVM* vm) {
                if (!vm) return;
                const jint state = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
                if (state == JNI_EDETACHED && vm->AttachCurrentThread(&env, nullptr) == JNI_OK) attached = true;
                else if (state != JNI_OK) env = nullptr;
            }

            ~JniThread() {
                if (attached && javaVm) javaVm->DetachCurrentThread();
            }
        };

        bool ClearException(JNIEnv* env) {
            if (!env || !env->ExceptionCheck()) return false;
            env->ExceptionClear();
            return true;
        }

        bool WriteMediaStore(const std::string& filename, const std::vector<std::uint8_t>& bytes) {
            JniThread thread(javaVm);
            JNIEnv* env = thread.env;
            if (!env || env->PushLocalFrame(64) != JNI_OK) return false;

            bool success = false;
            jobject uri = nullptr;
            jobject resolver = nullptr;
            jobject output = nullptr;
            jclass resolverClass = nullptr;

            do {
                jclass playerClass = unityPlayerClass;
                if (!playerClass) {
                    playerClass = env->FindClass("com/unity3d/player/UnityPlayer");
                    if (ClearException(env) || !playerClass) break;
                }

                const jfieldID activityField = env->GetStaticFieldID(playerClass, "currentActivity", "Landroid/app/Activity;");
                if (ClearException(env) || !activityField) break;
                jobject activity = env->GetStaticObjectField(playerClass, activityField);
                if (ClearException(env) || !activity) break;

                jclass contextClass = env->FindClass("android/content/Context");
                if (ClearException(env) || !contextClass) break;
                const jmethodID getResolver = env->GetMethodID(contextClass, "getContentResolver", "()Landroid/content/ContentResolver;");
                if (ClearException(env) || !getResolver) break;
                resolver = env->CallObjectMethod(activity, getResolver);
                if (ClearException(env) || !resolver) break;

                jclass downloadsClass = env->FindClass("android/provider/MediaStore$Downloads");
                if (ClearException(env) || !downloadsClass) break;
                const jfieldID externalUriField = env->GetStaticFieldID(downloadsClass, "EXTERNAL_CONTENT_URI", "Landroid/net/Uri;");
                if (ClearException(env) || !externalUriField) break;
                jobject collection = env->GetStaticObjectField(downloadsClass, externalUriField);
                if (ClearException(env) || !collection) break;

                jclass valuesClass = env->FindClass("android/content/ContentValues");
                if (ClearException(env) || !valuesClass) break;
                const jmethodID valuesCtor = env->GetMethodID(valuesClass, "<init>", "()V");
                const jmethodID putString = env->GetMethodID(valuesClass, "put", "(Ljava/lang/String;Ljava/lang/String;)V");
                const jmethodID putInteger = env->GetMethodID(valuesClass, "put", "(Ljava/lang/String;Ljava/lang/Integer;)V");
                if (ClearException(env) || !valuesCtor || !putString || !putInteger) break;
                jobject values = env->NewObject(valuesClass, valuesCtor);
                if (ClearException(env) || !values) break;

                jclass integerClass = env->FindClass("java/lang/Integer");
                if (ClearException(env) || !integerClass) break;
                const jmethodID valueOf = env->GetStaticMethodID(integerClass, "valueOf", "(I)Ljava/lang/Integer;");
                if (ClearException(env) || !valueOf) break;

                const auto putText = [&](const char* key, const char* value) {
                    jstring jkey = env->NewStringUTF(key);
                    jstring jvalue = env->NewStringUTF(value);
                    if (!jkey || !jvalue) return false;
                    env->CallVoidMethod(values, putString, jkey, jvalue);
                    return !ClearException(env);
                };
                const auto putPending = [&](int value) {
                    jstring key = env->NewStringUTF("is_pending");
                    jobject number = env->CallStaticObjectMethod(integerClass, valueOf, value);
                    if (ClearException(env) || !key || !number) return false;
                    env->CallVoidMethod(values, putInteger, key, number);
                    return !ClearException(env);
                };

                if (!putText("_display_name", filename.c_str()) ||
                    !putText("mime_type", "model/gltf-binary") ||
                    !putText("relative_path", "Download/Item Models/") ||
                    !putPending(1)) break;

                resolverClass = env->FindClass("android/content/ContentResolver");
                if (ClearException(env) || !resolverClass) break;
                const jmethodID insert = env->GetMethodID(resolverClass, "insert", "(Landroid/net/Uri;Landroid/content/ContentValues;)Landroid/net/Uri;");
                const jmethodID openOutput = env->GetMethodID(resolverClass, "openOutputStream", "(Landroid/net/Uri;)Ljava/io/OutputStream;");
                const jmethodID update = env->GetMethodID(resolverClass, "update", "(Landroid/net/Uri;Landroid/content/ContentValues;Ljava/lang/String;[Ljava/lang/String;)I");
                const jmethodID remove = env->GetMethodID(resolverClass, "delete", "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I");
                if (ClearException(env) || !insert || !openOutput || !update) break;

                uri = env->CallObjectMethod(resolver, insert, collection, values);
                if (ClearException(env) || !uri) break;
                output = env->CallObjectMethod(resolver, openOutput, uri);
                if (ClearException(env) || !output) break;

                jclass streamClass = env->FindClass("java/io/OutputStream");
                if (ClearException(env) || !streamClass) break;
                const jmethodID write = env->GetMethodID(streamClass, "write", "([B)V");
                const jmethodID close = env->GetMethodID(streamClass, "close", "()V");
                if (ClearException(env) || !write || !close) break;

                constexpr std::size_t chunkSize = 64 * 1024;
                for (std::size_t offset = 0; offset < bytes.size(); offset += chunkSize) {
                    const std::size_t count = std::min(chunkSize, bytes.size() - offset);
                    jbyteArray chunk = env->NewByteArray(static_cast<jsize>(count));
                    if (ClearException(env) || !chunk) break;
                    env->SetByteArrayRegion(chunk, 0, static_cast<jsize>(count), reinterpret_cast<const jbyte*>(bytes.data() + offset));
                    if (ClearException(env)) { env->DeleteLocalRef(chunk); break; }
                    env->CallVoidMethod(output, write, chunk);
                    env->DeleteLocalRef(chunk);
                    if (ClearException(env)) break;
                    if (offset + count >= bytes.size()) success = true;
                }
                env->CallVoidMethod(output, close);
                if (ClearException(env)) success = false;
                output = nullptr;
                if (!success || !putPending(0)) {
                    success = false;
                    break;
                }
                env->CallIntMethod(resolver, update, uri, values, nullptr, nullptr);
                if (ClearException(env)) success = false;
            } while (false);

            if (!success && uri && resolver && resolverClass) {
                const jmethodID remove = env->GetMethodID(resolverClass, "delete", "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I");
                if (remove) env->CallIntMethod(resolver, remove, uri, nullptr, nullptr);
                ClearException(env);
            }
            env->PopLocalFrame(nullptr);
            return success;
        }

        bool WriteFile(const std::string& filename, const std::vector<std::uint8_t>& bytes) {
            if (WriteMediaStore(filename, bytes)) return true;
            std::error_code error;
            const std::filesystem::path folder("/sdcard/Download/Item Models");
            std::filesystem::create_directories(folder, error);
            if (error) return false;
            std::ofstream file(folder / filename, std::ios::binary | std::ios::trunc);
            if (!file) return false;
            file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            return file.good();
        }

        void Align(std::vector<std::uint8_t>& data) {
            while (data.size() % 4) data.push_back(0);
        }

        void AppendU32(std::vector<std::uint8_t>& data, std::uint32_t value) {
            data.push_back(static_cast<std::uint8_t>(value & 0xFF));
            data.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
            data.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
            data.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
        }

        void AppendRaw(std::vector<std::uint8_t>& data, const void* source, std::size_t size) {
            const auto* bytes = static_cast<const std::uint8_t*>(source);
            data.insert(data.end(), bytes, bytes + size);
        }

        struct GlbBuilder {
            std::vector<std::uint8_t> binary;
            Json views = Json::array();
            Json accessors = Json::array();
            Json materials = Json::array();
            Json primitives = Json::array();

            int AddFloats(const std::vector<float>& values, int count, int components, const char* type, bool bounds) {
                if (values.empty() || count <= 0) return -1;
                Align(binary);
                const std::size_t offset = binary.size();
                AppendRaw(binary, values.data(), values.size() * sizeof(float));
                const int view = static_cast<int>(views.size());
                views.push_back({{"buffer", 0}, {"byteOffset", offset}, {"byteLength", values.size() * sizeof(float)}, {"target", 34962}});
                Json accessor = {{"bufferView", view}, {"componentType", 5126}, {"count", count}, {"type", type}};
                if (bounds) {
                    std::vector<float> minimum(static_cast<std::size_t>(components), std::numeric_limits<float>::max());
                    std::vector<float> maximum(static_cast<std::size_t>(components), std::numeric_limits<float>::lowest());
                    for (int i = 0; i < count; ++i) {
                        for (int c = 0; c < components; ++c) {
                            const float value = values[static_cast<std::size_t>(i) * components + c];
                            minimum[c] = std::min(minimum[c], value);
                            maximum[c] = std::max(maximum[c], value);
                        }
                    }
                    accessor["min"] = minimum;
                    accessor["max"] = maximum;
                }
                accessors.push_back(std::move(accessor));
                return static_cast<int>(accessors.size()) - 1;
            }

            int AddIndices(const std::vector<std::uint32_t>& values) {
                if (values.empty()) return -1;
                Align(binary);
                const std::size_t offset = binary.size();
                AppendRaw(binary, values.data(), values.size() * sizeof(std::uint32_t));
                const int view = static_cast<int>(views.size());
                views.push_back({{"buffer", 0}, {"byteOffset", offset}, {"byteLength", values.size() * sizeof(std::uint32_t)}, {"target", 34963}});
                const auto [minimum, maximum] = std::minmax_element(values.begin(), values.end());
                accessors.push_back({
                    {"bufferView", view}, {"componentType", 5125}, {"count", values.size()},
                    {"type", "SCALAR"}, {"min", {*minimum}}, {"max", {*maximum}}
                });
                return static_cast<int>(accessors.size()) - 1;
            }

            int AddMaterial(::Material* material) {
                Color color{1.0f, 1.0f, 1.0f, 1.0f};
                static BNM::Method<Color> getColor = BNM::Class("UnityEngine", "Material").GetMethod("get_color", 0);
                if (material && getColor.IsValid()) {
                    try { color = getColor[reinterpret_cast<void*>(material)](); } catch (...) {}
                }
                materials.push_back({
                    {"name", "Material"},
                    {"pbrMetallicRoughness", {
                        {"baseColorFactor", {color.r, color.g, color.b, color.a}},
                        {"metallicFactor", 0.0f},
                        {"roughnessFactor", 0.82f}
                    }},
                    {"doubleSided", true},
                    {"alphaMode", color.a < 0.999f ? "BLEND" : "OPAQUE"}
                });
                return static_cast<int>(materials.size()) - 1;
            }
        };

        bool AddRenderer(GlbBuilder& glb, ::Component* component, ::Transform* root, void* mesh,
                         const std::vector<::Material*>& materials) {
            if (!component || !root || !mesh) return false;

            static BNM::Class meshClass("UnityEngine", "Mesh");
            static BNM::Class transformClass("UnityEngine", "Transform");
            static BNM::Method<Array<Vector3>*> getVertices = meshClass.GetMethod("get_vertices", 0);
            static BNM::Method<Array<Vector3>*> getNormals = meshClass.GetMethod("get_normals", 0);
            static BNM::Method<Array<Vector2>*> getUv = meshClass.GetMethod("get_uv", 0);
            static BNM::Method<int> getSubMeshCount = meshClass.GetMethod("get_subMeshCount", 0);
            static BNM::Method<Array<int>*> getTriangles = meshClass.GetMethod("GetTriangles", 1);
            static BNM::Method<Vector3> transformPoint = transformClass.GetMethod("TransformPoint", 1);
            static BNM::Method<Vector3> inverseTransformPoint = transformClass.GetMethod("InverseTransformPoint", 1);
            static BNM::Method<Vector3> transformDirection = transformClass.GetMethod("TransformDirection", 1);
            static BNM::Method<Vector3> inverseTransformDirection = transformClass.GetMethod("InverseTransformDirection", 1);
            if (!getVertices.IsValid() || !getSubMeshCount.IsValid() || !getTriangles.IsValid() ||
                !transformPoint.IsValid() || !inverseTransformPoint.IsValid()) return false;

            auto* vertices = getVertices[mesh]();
            if (!vertices || vertices->GetSize() < 3) return false;
            const std::size_t vertexCount = vertices->GetSize();
            const Vector3 rootScale = root->GetLocalScale();
            ::Transform* meshTransform = component->GetTransform();
            if (!meshTransform) return false;

            std::vector<float> positions;
            positions.reserve(vertexCount * 3);
            std::vector<float> normals;
            std::vector<float> uvs;
            auto* sourceVertices = vertices->GetData();

            Array<Vector3>* sourceNormals = getNormals.IsValid() ? getNormals[mesh]() : nullptr;
            Array<Vector2>* sourceUv = getUv.IsValid() ? getUv[mesh]() : nullptr;
            const bool hasNormals = sourceNormals && sourceNormals->GetSize() == vertexCount &&
                                    transformDirection.IsValid() && inverseTransformDirection.IsValid();
            const bool hasUv = sourceUv && sourceUv->GetSize() == vertexCount;

            if (hasNormals) normals.reserve(vertexCount * 3);
            if (hasUv) uvs.reserve(vertexCount * 2);

            for (std::size_t i = 0; i < vertexCount; ++i) {
                Vector3 world = transformPoint[meshTransform](sourceVertices[i]);
                Vector3 local = inverseTransformPoint[root](world);
                positions.push_back(local.x * rootScale.x);
                positions.push_back(local.y * rootScale.y);
                positions.push_back(-local.z * rootScale.z);

                if (hasNormals) {
                    Vector3 worldNormal = transformDirection[meshTransform](sourceNormals->GetData()[i]);
                    Vector3 localNormal = inverseTransformDirection[root](worldNormal);
                    float nx = localNormal.x / (std::abs(rootScale.x) > 0.00001f ? rootScale.x : 1.0f);
                    float ny = localNormal.y / (std::abs(rootScale.y) > 0.00001f ? rootScale.y : 1.0f);
                    float nz = localNormal.z / (std::abs(rootScale.z) > 0.00001f ? rootScale.z : 1.0f);
                    const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
                    if (length > 0.00001f) { nx /= length; ny /= length; nz /= length; }
                    normals.insert(normals.end(), {nx, ny, -nz});
                }
                if (hasUv) {
                    uvs.push_back(sourceUv->GetData()[i].x);
                    uvs.push_back(1.0f - sourceUv->GetData()[i].y);
                }
            }

            const int positionAccessor = glb.AddFloats(positions, static_cast<int>(vertexCount), 3, "VEC3", true);
            const int normalAccessor = hasNormals ? glb.AddFloats(normals, static_cast<int>(vertexCount), 3, "VEC3", false) : -1;
            const int uvAccessor = hasUv ? glb.AddFloats(uvs, static_cast<int>(vertexCount), 2, "VEC2", false) : -1;
            const int subMeshCount = std::clamp(getSubMeshCount[mesh](), 0, 64);
            bool added = false;

            for (int sub = 0; sub < subMeshCount; ++sub) {
                Array<int>* sourceIndices = getTriangles[mesh](sub);
                if (!sourceIndices || sourceIndices->GetSize() < 3) continue;
                const auto* raw = sourceIndices->GetData();
                std::vector<std::uint32_t> indices;
                indices.reserve(sourceIndices->GetSize());
                for (std::size_t i = 0; i + 2 < sourceIndices->GetSize(); i += 3) {
                    const int a = raw[i];
                    const int b = raw[i + 1];
                    const int c = raw[i + 2];
                    if (a < 0 || b < 0 || c < 0 ||
                        static_cast<std::size_t>(a) >= vertexCount ||
                        static_cast<std::size_t>(b) >= vertexCount ||
                        static_cast<std::size_t>(c) >= vertexCount) continue;
                    indices.push_back(static_cast<std::uint32_t>(a));
                    indices.push_back(static_cast<std::uint32_t>(c));
                    indices.push_back(static_cast<std::uint32_t>(b));
                }
                if (indices.empty()) continue;
                const int indexAccessor = glb.AddIndices(indices);
                ::Material* material = sub < static_cast<int>(materials.size()) ? materials[static_cast<std::size_t>(sub)] : nullptr;
                const int materialIndex = glb.AddMaterial(material);
                Json attributes = {{"POSITION", positionAccessor}};
                if (normalAccessor >= 0) attributes["NORMAL"] = normalAccessor;
                if (uvAccessor >= 0) attributes["TEXCOORD_0"] = uvAccessor;
                glb.primitives.push_back({
                    {"attributes", std::move(attributes)},
                    {"indices", indexAccessor},
                    {"material", materialIndex},
                    {"mode", 4}
                });
                added = true;
            }
            return added;
        }

        std::vector<::Material*> SharedMaterials(::Renderer* renderer) {
            static BNM::Method<Array<::Material*>*> getShared = BNM::Class("UnityEngine", "Renderer").GetMethod("get_sharedMaterials", 0);
            if (!renderer || !getShared.IsValid()) return {};
            Array<::Material*>* array = getShared[renderer]();
            if (!array) return {};
            const auto* data = array->GetData();
            return {data, data + array->GetSize()};
        }

        bool BuildGlb(const std::string& id, std::vector<std::uint8_t>& output) {
            static BNM::Method<void*> getItemPrefab = Find("PrefabGenerator").GetMethod("GetItemPrefab", 1);
            static BNM::Method<::GameObject*> getView = BNM::Class("AnimalCompany", "GrabbableItemPrefab").GetMethod("get_view", 0);
            static BNM::Class meshFilterClass("UnityEngine", "MeshFilter");
            static BNM::Class skinnedClass("UnityEngine", "SkinnedMeshRenderer");
            static BNM::Method<Array<::Component*>*> getComponents = BNM::Class("UnityEngine", "GameObject").GetMethod("GetComponentsInChildren", 2);
            static BNM::Method<void*> getFilterMesh = meshFilterClass.GetMethod("get_sharedMesh", 0);
            static BNM::Method<void*> getSkinnedMesh = skinnedClass.GetMethod("get_sharedMesh", 0);

            if (!getItemPrefab.IsValid() || !getView.IsValid() || !getComponents.IsValid() ||
                !getFilterMesh.IsValid() || !getSkinnedMesh.IsValid()) return false;

            void* prefab = getItemPrefab(CreateMonoString(id));
            if (!prefab) return false;
            ::GameObject* view = getView[prefab]();
            if (!view) return false;
            ::Transform* root = reinterpret_cast<::Component*>(prefab)->GetTransform();
            if (!root) return false;

            GlbBuilder glb;
            auto* filters = getComponents[view](meshFilterClass.GetMonoType(), true);
            if (filters) {
                for (std::size_t i = 0; i < filters->GetSize(); ++i) {
                    ::Component* filter = filters->GetData()[i];
                    if (!filter) continue;
                    void* mesh = getFilterMesh[filter]();
                    if (!mesh) continue;
                    ::Component* rendererComponent = filter->GetGameObject()->GetComponent(::Renderer::GetType());
                    auto* renderer = reinterpret_cast<::Renderer*>(rendererComponent);
                    if (!renderer) continue;
                    AddRenderer(glb, filter, root, mesh, SharedMaterials(renderer));
                }
            }

            auto* skinned = getComponents[view](skinnedClass.GetMonoType(), true);
            if (skinned) {
                for (std::size_t i = 0; i < skinned->GetSize(); ++i) {
                    ::Component* rendererComponent = skinned->GetData()[i];
                    if (!rendererComponent) continue;
                    void* mesh = getSkinnedMesh[rendererComponent]();
                    if (!mesh) continue;
                    AddRenderer(glb, rendererComponent, root, mesh, SharedMaterials(reinterpret_cast<::Renderer*>(rendererComponent)));
                }
            }

            if (glb.primitives.empty() || glb.binary.empty()) return false;

            Json document = {
                {"asset", {{"version", "2.0"}, {"generator", "Blooded.AC Item Model Exporter"}}},
                {"scene", 0},
                {"scenes", Json::array({Json{{"nodes", Json::array({0})}}})},
                {"nodes", Json::array({Json{{"name", id}, {"mesh", 0}}})},
                {"meshes", Json::array({Json{{"name", id}, {"primitives", std::move(glb.primitives)}}})},
                {"materials", std::move(glb.materials)},
                {"accessors", std::move(glb.accessors)},
                {"bufferViews", std::move(glb.views)},
                {"buffers", Json::array({Json{{"byteLength", glb.binary.size()}}})}
            };

            std::string jsonText = document.dump();
            while (jsonText.size() % 4) jsonText.push_back(' ');
            Align(glb.binary);

            output.clear();
            output.reserve(12 + 8 + jsonText.size() + 8 + glb.binary.size());
            AppendU32(output, 0x46546C67);
            AppendU32(output, 2);
            AppendU32(output, static_cast<std::uint32_t>(12 + 8 + jsonText.size() + 8 + glb.binary.size()));
            AppendU32(output, static_cast<std::uint32_t>(jsonText.size()));
            AppendU32(output, 0x4E4F534A);
            AppendRaw(output, jsonText.data(), jsonText.size());
            AppendU32(output, static_cast<std::uint32_t>(glb.binary.size()));
            AppendU32(output, 0x004E4942);
            if (!glb.binary.empty()) AppendRaw(output, glb.binary.data(), glb.binary.size());
            return true;
        }

        std::string Filename(const std::string& id) {
            std::string name;
            name.reserve(id.size() + 4);
            for (unsigned char c : id) {
                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '-') name.push_back(static_cast<char>(c));
                else name.push_back('_');
            }
            return name + ".glb";
        }
    }

    void UseJava(JavaVM* vm, JNIEnv* env) {
        javaVm = vm;
        if (!env || unityPlayerClass) return;
        jclass local = env->FindClass("com/unity3d/player/UnityPlayer");
        if (ClearException(env) || !local) return;
        unityPlayerClass = reinterpret_cast<jclass>(env->NewGlobalRef(local));
        ClearException(env);
    }

    bool Supported() {
        static const bool ready = [] {
            const BNM::Class prefab = Find("PrefabGenerator");
            const BNM::Class mesh = BNM::Class("UnityEngine", "Mesh");
            return prefab.GetMethod("GetItemPrefab", 1).IsValid() &&
                   BNM::Class("AnimalCompany", "GrabbableItemPrefab").GetMethod("get_view", 0).IsValid() &&
                   mesh.GetMethod("get_vertices", 0).IsValid() &&
                   mesh.GetMethod("GetTriangles", 1).IsValid() &&
                   BNM::Class("UnityEngine", "MeshFilter").GetMethod("get_sharedMesh", 0).IsValid();
        }();
        return ready;
    }

    void Start() {
        if (active) {
            Runtime::Notify("Export Item Models", "An export is already running");
            return;
        }
        if (!Supported()) {
            Runtime::Notify("Export Item Models", "This game version does not expose the item model data");
            return;
        }
        active = true;
        nextItem = 0;
        exported = 0;
        skipped = 0;
        Runtime::Notify("Export Item Models", "Exporting " + std::to_string(Data::items.size()) + " items to Downloads/Item Models");
    }

    void Tick() {
        if (!active) return;
        if (nextItem >= Data::items.size()) {
            active = false;
            Runtime::Notify("Export Item Models", "Finished: " + std::to_string(exported) + " exported, " + std::to_string(skipped) + " skipped");
            return;
        }

        const std::string& id = Data::items[nextItem++];
        try {
            std::vector<std::uint8_t> bytes;
            if (BuildGlb(id, bytes) && WriteFile(Filename(id), bytes)) ++exported;
            else ++skipped;
        } catch (const std::exception& error) {
            ++skipped;
            __android_log_print(ANDROID_LOG_WARN, "Blooded.AC", "GLB export failed for %s: %s", id.c_str(), error.what());
        } catch (...) {
            ++skipped;
        }

        if (nextItem % 20 == 0 || nextItem == Data::items.size()) {
            Runtime::Notify("Export Item Models", std::to_string(nextItem) + " / " + std::to_string(Data::items.size()) +
                            " processed, " + std::to_string(exported) + " exported");
        }
        if (nextItem >= Data::items.size()) {
            active = false;
            Runtime::Notify("Export Item Models", "Finished: " + std::to_string(exported) + " exported, " + std::to_string(skipped) + " skipped");
        }
    }
}
