#include "Inventions.hpp"
#include "Logger.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"
#include "Prefabs.hpp"
#include "ItemMods.hpp"
#include "SpawnGuard.hpp"

#include <json.hpp>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <list>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace BloodedVR::Inventions {
    using namespace Game;
    using Json = nlohmann::json;
    using MonoString = BNM::Structures::Mono::String;

    struct ApiUserLoadoutStuckChild;

    struct ApiUserLoadoutItem {
        MonoString* itemID = nullptr;
        MonoString* jsonData = nullptr;
        std::int32_t stashPos = 0;
        BNM::Structures::Mono::Array<ApiUserLoadoutItem>* children = nullptr;
        BNM::Structures::Mono::Array<ApiUserLoadoutStuckChild>* stuckChildren = nullptr;
        BNM::Structures::Mono::Array<float>* grabPos = nullptr;
        BNM::Structures::Mono::Array<float>* grabRot = nullptr;
        std::int32_t state = 0;
        std::int32_t ammo = 0;
        std::uint8_t isBlueprint = 0;
        std::uint8_t pad0[3]{};
        std::int32_t scaleModifier = 0;
        std::uint8_t colorHue = 0;
        std::uint8_t pad1[3]{};
        std::int32_t colorSaturation = 0;
        std::uint8_t jellyStrength = 0;
        std::uint8_t pad2[7]{};
        MonoString* customState = nullptr;
    };

    struct ApiUserLoadoutStuckChild {
        ApiUserLoadoutItem item{};
        std::uint8_t subParentID = 0;
        std::uint8_t pad0[7]{};
        BNM::Structures::Mono::Array<float>* pos = nullptr;
        BNM::Structures::Mono::Array<float>* rot = nullptr;
        BNM::Structures::Mono::Array<float>* posePos = nullptr;
        BNM::Structures::Mono::Array<float>* poseRot = nullptr;
        std::uint8_t wasDynamicStuck = 0;
        std::uint8_t pad1[7]{};
    };

    namespace {
        constexpr std::size_t kMaxFileBytes = 5 * 1024 * 1024;
        struct LiveState {
            Ref<::Component> item;
            Pin root;
        };

        std::vector<std::string> files;
        std::list<std::unique_ptr<LiveState>> liveStates;

        std::filesystem::path Folder() { return Config::Folder() / "unityitems"; }

        enum class BuiltInShape { Single, Cluster, Row, Grid, Tower, Wall, Spiral, Ring, Stairs };

        struct BuiltIn {
            const char* key;
            const char* filename;
            const char* label;
            const char* itemID;
            BuiltInShape shape;
        };

        const std::vector<BuiltIn>& BuiltIns() {
            static const std::vector<BuiltIn> list = {
                {"brooms_in_one", "Blood Bot - 100 Brooms In One.json", "100 Brooms In One", "item_broom", BuiltInShape::Single},
                {"brooms_side_by_side", "Blood Bot - 100 Brooms Side By Side.json", "100 Brooms Next To Each Other", "item_broom", BuiltInShape::Row},
                {"broom_tower", "Blood Bot - Tower Of 100 Brooms.json", "Tower Of 100 Brooms", "item_broom", BuiltInShape::Tower},
                {"broom_wall", "Blood Bot - 100 Broom Wall.json", "100 Broom Wall", "item_broom", BuiltInShape::Wall},
                {"broom_spiral", "Blood Bot - 100 Broom Spiral.json", "100 Broom Spiral", "item_broom", BuiltInShape::Spiral},
                {"wicked_brooms", "Blood Bot - 100 Wicked Brooms.json", "100 Wicked Brooms In One", "item_broom_halloween", BuiltInShape::Single},
                {"rubber_ducks", "Blood Bot - 100 Rubber Ducks.json", "100 Rubber Ducks In One", "item_rubberducky", BuiltInShape::Single},
                {"bananas", "Blood Bot - 100 Bananas.json", "100 Bananas In One", "item_banana", BuiltInShape::Single},
                {"gold_bars", "Blood Bot - 100 Gold Bars.json", "100 Gold Bars In One", "item_goldbar", BuiltInShape::Single}
            };
            return list;
        }

        Json EmptyItem(const char* itemID) {
            return {
                {"itemID", itemID},
                {"jsonData", ""},
                {"stashPos", 0},
                {"children", Json::array()},
                {"stuckChildren", Json::array()},
                {"grabPos", Json::array()},
                {"grabRot", Json::array()},
                {"state", 0},
                {"ammo", 0},
                {"isBlueprint", false},
                {"scaleModifier", 0},
                {"colorHue", 0},
                {"colorSaturation", 0},
                {"jellyStrength", 0},
                {"customState", ""}
            };
        }

        Json BuiltInDocument(const char* itemID, int count, BuiltInShape shape) {
            Json root = EmptyItem(itemID);
            const int attached = count - 1;
            const int columns = std::min(10, std::max(1, attached));
            const int rows = (attached + columns - 1) / columns;
            for (int index = 0; index < attached; ++index) {
                double x = 0.0;
                double y = 0.0;
                double z = 0.0;
                switch (shape) {
                    case BuiltInShape::Single:
                        x = 0.0;
                        y = 0.0;
                        z = 0.0;
                        break;
                    case BuiltInShape::Cluster: {
                        const int layers = (attached + 24) / 25;
                        x = (index % 5 - 2) * 0.18;
                        y = (index / 25 - (layers - 1) / 2.0) * 0.18;
                        z = (index / 5 % 5 - 2) * 0.18;
                        break;
                    }
                    case BuiltInShape::Row: {
                        const int side = index / 2 + 1;
                        x = (index % 2 == 0 ? -side : side) * 1.1;
                        break;
                    }
                    case BuiltInShape::Grid:
                        x = (index % columns - (columns - 1) / 2.0) * 1.4;
                        z = (index / columns - (rows - 1) / 2.0) * 1.4;
                        break;
                    case BuiltInShape::Tower:
                        y = (index + 1) * 0.85;
                        break;
                    case BuiltInShape::Wall:
                        x = (index % columns - (columns - 1) / 2.0) * 1.4;
                        y = (index / columns) * 0.85;
                        break;
                    case BuiltInShape::Spiral: {
                        const double angle = index * 0.52;
                        const double radius = 0.25 + std::sqrt(static_cast<double>(index)) * 0.18;
                        x = std::cos(angle) * radius;
                        y = index * 0.035;
                        z = std::sin(angle) * radius;
                        break;
                    }
                    case BuiltInShape::Ring: {
                        const double angle = 6.283185307179586 * index / std::max(1, attached);
                        const double radius = std::max(1.5, attached * 0.055);
                        x = std::cos(angle) * radius;
                        z = std::sin(angle) * radius;
                        break;
                    }
                    case BuiltInShape::Stairs:
                        x = index * 0.85;
                        y = (index + 1) * 0.45;
                        break;
                }
                constexpr double spacing = 0.15;
                x *= spacing;
                y *= spacing;
                z *= spacing;
                root["stuckChildren"].push_back({
                    {"item", EmptyItem(itemID)},
                    {"subParentID", 0},
                    {"pos", {x, y, z}},
                    {"rot", {0.0, 0.0, 0.0, 1.0}},
                    {"posePos", {0.0, 0.0, 0.0}},
                    {"poseRot", {0.0, 0.0, 0.0, 1.0}},
                    {"wasDynamicStuck", false}
                });
            }
            return {{"version", 1}, {"rootItem", std::move(root)}};
        }

        void InstallBuiltIns() {
            std::error_code error;
            std::filesystem::create_directories(Folder(), error);
            for (const BuiltIn& builtIn : BuiltIns()) {
                const std::filesystem::path path = Folder() / builtIn.filename;
                std::ofstream stream(path, std::ios::binary | std::ios::trunc);
                if (stream) stream << BuiltInDocument(builtIn.itemID, 100, builtIn.shape).dump();
            }
        }

        BNM::Class StateType() {
            static BNM::Class type = Find("GrabbableItemState");
            return type;
        }

        BNM::Class TempRootType() {
            static BNM::Class generic("SpatialSys.ObservableState", "TempStateRoot`1");
            return generic.GetGeneric({StateType().GetCompileTimeClass()});
        }

        BNM::Class ItemType() {
            static BNM::Class type = Find("GrabbableItem");
            return type;
        }

        BNM::Class ApiItemType() {
            static BNM::Class type("AnimalCompany.API", "ApiUserLoadoutItem", BNM::Image("AnimalCompany.dll"));
            return type;
        }

        BNM::Class ApiStuckType() {
            static BNM::Class type("AnimalCompany.API", "ApiUserLoadoutStuckChild", BNM::Image("AnimalCompany.dll"));
            return type;
        }

        bool FieldOffset(BNM::Class type, const char* name, std::size_t expected) {
            const BNM::FieldBase field = type.GetField(name);
            return field.IsValid() && static_cast<std::size_t>(field.GetOffset()) == expected;
        }

        bool LayoutSupported() {
            static const bool supported = [] {
                const BNM::Class item = ApiItemType();
                const BNM::Class stuck = ApiStuckType();
                if (!item.IsValid() || !stuck.IsValid()) return false;
                const bool itemOK =
                    FieldOffset(item, "itemID", offsetof(ApiUserLoadoutItem, itemID)) &&
                    FieldOffset(item, "jsonData", offsetof(ApiUserLoadoutItem, jsonData)) &&
                    FieldOffset(item, "stashPos", offsetof(ApiUserLoadoutItem, stashPos)) &&
                    FieldOffset(item, "children", offsetof(ApiUserLoadoutItem, children)) &&
                    FieldOffset(item, "stuckChildren", offsetof(ApiUserLoadoutItem, stuckChildren)) &&
                    FieldOffset(item, "grabPos", offsetof(ApiUserLoadoutItem, grabPos)) &&
                    FieldOffset(item, "grabRot", offsetof(ApiUserLoadoutItem, grabRot)) &&
                    FieldOffset(item, "state", offsetof(ApiUserLoadoutItem, state)) &&
                    FieldOffset(item, "ammo", offsetof(ApiUserLoadoutItem, ammo)) &&
                    FieldOffset(item, "isBlueprint", offsetof(ApiUserLoadoutItem, isBlueprint)) &&
                    FieldOffset(item, "scaleModifier", offsetof(ApiUserLoadoutItem, scaleModifier)) &&
                    FieldOffset(item, "colorHue", offsetof(ApiUserLoadoutItem, colorHue)) &&
                    FieldOffset(item, "colorSaturation", offsetof(ApiUserLoadoutItem, colorSaturation)) &&
                    FieldOffset(item, "jellyStrength", offsetof(ApiUserLoadoutItem, jellyStrength)) &&
                    FieldOffset(item, "customState", offsetof(ApiUserLoadoutItem, customState));
                const bool stuckOK =
                    FieldOffset(stuck, "item", offsetof(ApiUserLoadoutStuckChild, item)) &&
                    FieldOffset(stuck, "subParentID", offsetof(ApiUserLoadoutStuckChild, subParentID)) &&
                    FieldOffset(stuck, "pos", offsetof(ApiUserLoadoutStuckChild, pos)) &&
                    FieldOffset(stuck, "rot", offsetof(ApiUserLoadoutStuckChild, rot)) &&
                    FieldOffset(stuck, "posePos", offsetof(ApiUserLoadoutStuckChild, posePos)) &&
                    FieldOffset(stuck, "poseRot", offsetof(ApiUserLoadoutStuckChild, poseRot)) &&
                    FieldOffset(stuck, "wasDynamicStuck", offsetof(ApiUserLoadoutStuckChild, wasDynamicStuck));
                return itemOK && stuckOK;
            }();
            return supported;
        }

        const Json* Member(const Json& value, const char* name) {
            return value.is_object() && value.contains(name) ? &value[name] : nullptr;
        }

        std::string StringValue(const Json& value, const char* name, const std::string& fallback = {}) {
            const Json* entry = Member(value, name);
            return entry && entry->is_string() ? entry->get<std::string>() : fallback;
        }

        void Prune() {
            std::erase_if(liveStates, [](const std::unique_ptr<LiveState>& state) { return !state->item.Get(); });
        }

        class InventionSpawnScope {
        public:
            InventionSpawnScope() { ItemMods::BeginInventionSpawn(); }
            ~InventionSpawnScope() { ItemMods::EndInventionSpawn(); }
            InventionSpawnScope(const InventionSpawnScope&) = delete;
            InventionSpawnScope& operator=(const InventionSpawnScope&) = delete;
        };

        int ItemVersion(const Json& document) {
            const Json* version = Member(document, "version");
            if (version && version->is_number_integer()) return version->get<int>();
            static BNM::Field<int> field = StateType().GetField("SERIALIZE_VERSION");
            return field.IsValid() ? field.Get() : 1;
        }

        bool ExtractRoot(const Json& document, Json& rootItem) {
            if (!document.is_object()) return false;
            if (const Json* root = Member(document, "rootItem"); root && root->is_object()) {
                rootItem = *root;
                return true;
            }
            if (const Json* item = Member(document, "item"); item && item->is_object() && Member(*item, "itemID")) {
                rootItem = *item;
                return true;
            }
            if (Member(document, "itemID")) {
                rootItem = document;
                return true;
            }
            const Json* documents = Member(document, "documents");
            if (documents && documents->is_array() && !documents->empty()) {
                const std::string activeId = StringValue(document, "activeDocumentId");
                const Json* selected = nullptr;
                for (const Json& entry : *documents) {
                    if (!entry.is_object()) continue;
                    if (!activeId.empty() && StringValue(entry, "id") == activeId) {
                        selected = &entry;
                        break;
                    }
                    if (!selected) selected = &entry;
                }
                if (selected) {
                    const Json* root = Member(*selected, "root");
                    if (root && root->is_object() && Member(*root, "itemID")) {
                        rootItem = *root;
                        return true;
                    }
                }
            }
            return false;
        }
    }

    void Reload() {
        std::vector<std::string> found;
        std::error_code error;
        std::filesystem::create_directories(Folder(), error);
        InstallBuiltIns();
        error.clear();
        for (std::filesystem::directory_iterator it(Folder(), error), end; !error && it != end; it.increment(error)) {
            if (!it->is_regular_file(error)) continue;
            std::string extension = it->path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (extension == ".json") found.push_back(it->path().filename().string());
        }
        std::sort(found.begin(), found.end());
        files = std::move(found);
    }

    std::vector<std::string> Names() {
        Reload();
        return files;
    }

    void ShowFolder() {
        std::error_code error;
        std::filesystem::create_directories(Folder(), error);
        Runtime::Notify("Inventions Folder", "Put your .json files in: " + Folder().string());
    }

    void Spawn(const std::string& name) {
        std::string stage = "checking invention file";
        Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
        const auto fail = [&](const std::string& message) {
            Logger::Write(Logger::Level::Error, "Inventions", name + " / " + stage + ": " + message);
            Runtime::Notify("Inventions", message);
        };
        Logger::Write(Logger::Level::Info, "Inventions", "Loading " + name);
        try {
            const std::filesystem::path filename(name);
            std::string extension = filename.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (filename.filename() != filename || extension != ".json") {
                fail("Choose a .json file from the list");
                return;
            }
            stage = "opening invention file";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            const std::filesystem::path path = Folder() / filename;
            std::error_code error;
            const std::uintmax_t size = std::filesystem::file_size(path, error);
            if (error || size == 0 || size > kMaxFileBytes) {
                fail("File is missing, empty or too large");
                return;
            }
            std::ifstream stream(path, std::ios::binary);
            if (!stream) {
                fail("Could not read " + name);
                return;
            }
            stage = "parsing invention JSON";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            const Json document = Json::parse(stream);
            Json rootJson;
            stage = "finding root item";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            if (!ExtractRoot(document, rootJson)) {
                fail("No root item was found in " + name);
                return;
            }
            stage = "checking game API layout";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            if (!LayoutSupported()) {
                fail("This game's API item layout is not supported");
                return;
            }
            stage = "looking up the game's invention JSON parser";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            const BNM::Class parserType = Find("GoopInventionPreviewBuilder");
            BNM::Method<ApiUserLoadoutItem> parseLoadoutItem = parserType.GetMethod("ParseLoadoutItemJson", 1);
            if (!parserType.IsValid() || !parseLoadoutItem.IsValid()) {
                fail("The game's invention JSON parser was not found");
                return;
            }
            Il2CppObject* parserInstance = nullptr;
            if (!parseLoadoutItem._isStatic) {
                stage = "creating the game's invention JSON parser";
                Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
                const BNM::Exception parserException = BNM::TryInvoke([&] { parserInstance = parserType.CreateNewObjectParameters(); });
                if (parserException.IsValid()) {
                    fail("JSON parser initialization failed: " + parserException.ClassName() + ": " + parserException.Message());
                    return;
                }
                if (!parserInstance) {
                    fail("Could not create the game's invention JSON parser");
                    return;
                }
            }
            stage = "parsing invention with the game's own parser";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            ApiUserLoadoutItem apiItem{};
            const std::string rootText = rootJson.dump();
            MonoString* rootString = BNM::CreateMonoString(rootText);
            const BNM::Exception parseException = BNM::TryInvoke([&] {
                apiItem = parseLoadoutItem._isStatic ? parseLoadoutItem(rootString) : parseLoadoutItem[parserInstance](rootString);
            });
            if (parseException.IsValid()) {
                fail("Game JSON parser failed: " + parseException.ClassName() + ": " + parseException.Message());
                return;
            }
            if (!apiItem.itemID) {
                fail("The game's parser returned an empty root item");
                return;
            }
            stage = "looking up original TempStateRoot methods";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            const BNM::Class stateType = StateType();
            const BNM::Class rootType = TempRootType();
            BNM::Method<void> rootCtor = rootType.GetMethod(".ctor", 1);
            BNM::Method<Il2CppObject*> getState = rootType.GetMethod("get_state", 0);
            BNM::Method<void> fromAPI = stateType.GetMethod("FromAPI", 5);
            if (!stateType.IsValid() || !rootType.IsValid() || !rootCtor.IsValid() || !getState.IsValid() || !fromAPI.IsValid()) {
                fail("Game invention state methods are unavailable");
                return;
            }
            stage = "creating TempStateRoot<GrabbableItemState>";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            Il2CppObject* stateRoot = rootType.CreateNewInstance();
            if (!stateRoot) {
                fail("Could not create the invention state root");
                return;
            }
            auto stateHold = std::make_unique<LiveState>();
            stateHold->root.Set(stateRoot);
            stage = "initializing TempStateRoot with its original constructor";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            const BNM::Exception rootException = BNM::TryInvoke([&] { rootCtor[stateRoot](static_cast<Il2CppObject*>(nullptr)); });
            if (rootException.IsValid()) {
                fail("State root failed: " + rootException.ClassName() + ": " + rootException.Message());
                return;
            }
            stage = "reading GrabbableItemState from TempStateRoot";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            Il2CppObject* state = nullptr;
            const BNM::Exception getStateException = BNM::TryInvoke([&] { state = getState[stateRoot](); });
            if (getStateException.IsValid()) {
                fail("State root failed: " + getStateException.ClassName() + ": " + getStateException.Message());
                return;
            }
            if (!state) {
                fail("The initialized state root returned no item state");
                return;
            }
            stage = "converting invention data with FromAPI";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            const BNM::Exception fromAPIException = BNM::TryInvoke([&] { fromAPI[state](apiItem, ItemVersion(document), false, false, true); });
            if (fromAPIException.IsValid()) {
                fail("FromAPI failed: " + fromAPIException.ClassName() + ": " + fromAPIException.Message());
                return;
            }
            stage = "applying stashable setting";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            if (Options::inventionStashable.On()) {
                BNM::Method<void> setBlueprint = stateType.GetMethod("SetIsBlueprintRecursive", 1);
                if (!setBlueprint.IsValid()) {
                    fail("Stashable mode is unavailable in this game version");
                    return;
                }
                setBlueprint[state](false);
            }
            stage = "checking player and spawn position";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            const std::string id = StringValue(rootJson, "itemID");
            if (!player || !player->Head()) {
                fail("Join a room before spawning an invention");
                return;
            }
            const Vector3 head = player->Head()->GetPosition();
            Vector3 forward = player->Head()->GetForward();
            forward.y = 0.0f;
            if (forward.sqrMagnitude() < 0.0001f) forward = Vector3(0, 0, 1);
            forward = Vector3::Normalize(forward);
            const Vector3 position = head + forward * 3.0f;
            static BNM::Method<Il2CppObject*> spawn = Find("PrefabGenerator").GetMethod("SpawnItem", {"itemID", "position", "rotation", "onBeforeSpawned", "source"});
            static BNM::Method<Il2CppObject*> oldSpawn = Find("PrefabGenerator").GetMethod("SpawnItem", {"itemID", "position", "rotation", "onBeforeSpawned"});
            if (!spawn.IsValid() && !oldSpawn.IsValid()) {
                fail("PrefabGenerator.SpawnItem was not found");
                return;
            }
            stage = "resolving PrefabGenerator instance";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            static BNM::Field<Il2CppObject*> generatorField = Find("PrefabGenerator").GetField("_instance");
            if (!generatorField.IsValid()) {
                fail("PrefabGenerator instance field was not found");
                return;
            }
            Il2CppObject* generator = generatorField.Get();
            if (!generator) {
                fail("PrefabGenerator is not initialized");
                return;
            }
            stage = "calling PrefabGenerator.SpawnItem";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            if (!SpawnGuard::Begin(id)) return;
            InventionSpawnScope preserveItems;
            Il2CppObject* networkObject = spawn.IsValid()
                ? spawn[generator](BNM::CreateMonoString(id), position, Quaternion::LookRotation(forward), nullptr, 1)
                : oldSpawn[generator](BNM::CreateMonoString(id), position, Quaternion::LookRotation(forward), nullptr);
            if (!networkObject) {
                fail("The game could not spawn the root item");
                return;
            }
            stage = "locating spawned GrabbableItem";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            Prefabs::Track(networkObject);
            auto* spawned = reinterpret_cast<::Component*>(networkObject);
            ::Component* item = spawned->GetComponent(ItemType().GetMonoType());
            if (!item || !item->Alive()) item = spawned->GetComponentInChildren(ItemType().GetMonoType(), true);
            if (!item || !item->Alive()) {
                fail("The spawned object has no GrabbableItem component");
                return;
            }
            static BNM::Method<void> deserialize = ItemType().GetMethod("Deserialize", 5);
            if (!deserialize.IsValid()) {
                fail("GrabbableItem.Deserialize was not found");
                return;
            }
            stage = "deserializing invention into spawned item";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            deserialize[item](state, false, false, false, false);
            ItemMods::Hold(spawned, true);
            stage = "finishing spawned invention";
            Logger::SetCheckpoint(("Invention " + name + ": " + stage).c_str());
            stateHold->item.Set(item);
            liveStates.push_back(std::move(stateHold));
            Prune();
            Logger::Write(Logger::Level::Info, "Inventions", "Spawned " + name);
            Runtime::Notify("Invention Spawned", name);
        } catch (const std::exception& error) {
            fail("Failed while " + stage + ": " + error.what());
        } catch (...) {
            fail("Failed while " + stage);
        }
    }
    
    std::string SpawnBuiltIn(const std::string& key) {
        const auto found = std::find_if(BuiltIns().begin(), BuiltIns().end(), [&](const BuiltIn& entry) { return key == entry.key; });
        if (found == BuiltIns().end()) return {};
        InstallBuiltIns();
        Spawn(found->filename);
        return found->label;
    }

    std::string SpawnCustom(const std::string& itemID, int count, const std::string& layout) {
        if (count < 1 || count > 250) return {};
        if (std::find(Data::items.begin(), Data::items.end(), itemID) == Data::items.end()) return {};

        BuiltInShape shape;
        if (layout == "single") shape = BuiltInShape::Single;
        else if (layout == "cluster") shape = BuiltInShape::Cluster;
        else if (layout == "row") shape = BuiltInShape::Row;
        else if (layout == "grid") shape = BuiltInShape::Grid;
        else if (layout == "tower") shape = BuiltInShape::Tower;
        else if (layout == "wall") shape = BuiltInShape::Wall;
        else if (layout == "spiral") shape = BuiltInShape::Spiral;
        else if (layout == "ring") shape = BuiltInShape::Ring;
        else if (layout == "stairs") shape = BuiltInShape::Stairs;
        else return {};

        std::error_code error;
        std::filesystem::create_directories(Folder(), error);
        if (error) return {};

        std::string filename = "Blood Bot - Generated " + std::to_string(count) + " " + itemID + " " + layout + ".json";
        const std::filesystem::path path = Folder() / filename;
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        if (!stream) return {};
        stream << BuiltInDocument(itemID.c_str(), count, shape).dump();
        stream.close();
        if (!stream) return {};

        Spawn(filename);
        std::string label = itemID.starts_with("item_") ? itemID.substr(5) : itemID;
        std::replace(label.begin(), label.end(), '_', ' ');
        return std::to_string(count) + " " + label + " " + layout;
    }

}
