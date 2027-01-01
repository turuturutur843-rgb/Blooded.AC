#include "Inventions.hpp"
#include "BotBrain.hpp"
#include "Logger.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Game.hpp"
#include "Prefabs.hpp"
#include "ItemMods.hpp"
#include "Room.hpp"
#include "SpawnGuard.hpp"

#include <json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <ctime>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <list>
#include <memory>
#include <string>
#include <system_error>
#include <unordered_set>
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

        struct RecoveryTask {
            Json entry;
            Ref<::Component> item;
            int version = 1;
            int failures = 0;
            bool pending = true;
            bool initialDone = false;
            bool initialSucceeded = false;
            bool paused = false;
            double spawnedAt = 0.0;
            double retryAt = 0.0;
        };

        std::vector<std::unique_ptr<RecoveryTask>> recoveryTasks;
        std::string recoveryRoom;
        double nextRecoverySpawn = 0.0;
        std::size_t recoveryInitialTotal = 0;
        std::size_t recoveryInitialSucceeded = 0;
        bool recoveryFinishedNotified = false;
        double nextRecoveryCheck = 0.0;
        double nextRecoveryNotice = 0.0;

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

        bool SafeGeneratedVector(const Json* source, std::size_t count, double limit, Json& output) {
            if (!source || !source->is_array() || source->size() != count) return false;
            output = Json::array();
            for (const Json& value : *source) {
                if (!value.is_number()) return false;
                const double number = value.get<double>();
                if (!std::isfinite(number) || std::abs(number) > limit) return false;
                output.push_back(number);
            }
            return true;
        }

        int GeneratedInteger(const Json& source, const char* key, int fallback, int minimum, int maximum) {
            const Json* value = Member(source, key);
            if (!value || !value->is_number_integer()) return fallback;
            long long number = fallback;
            try { number = value->get<long long>(); } catch (...) { return fallback; }
            return static_cast<int>(std::clamp(number, static_cast<long long>(minimum), static_cast<long long>(maximum)));
        }

        std::string GeneratedText(const Json& source, const char* key, const std::string& fallback, std::size_t limit) {
            const std::string value = StringValue(source, key, fallback);
            return value.substr(0, limit);
        }

        bool SafeGeneratedItem(const Json& source, Json& output, const std::unordered_set<std::string>& allowed,
                               int depth, std::size_t& total) {
            if (!source.is_object() || depth > 4 || ++total > 80) return false;
            const std::string id = StringValue(source, "itemID");
            if (id.empty() || !allowed.contains(id) || SpawnGuard::Blocked(id) || BotBrain::Harmful(id)) return false;

            output = EmptyItem(id.c_str());
            output["jsonData"] = GeneratedText(source, "jsonData", "", 4096);
            output["customState"] = GeneratedText(source, "customState", "", 2048);
            output["stashPos"] = GeneratedInteger(source, "stashPos", 0, 0, 1000);
            output["state"] = GeneratedInteger(source, "state", 0, 0, 100000);
            output["ammo"] = GeneratedInteger(source, "ammo", 0, 0, 100000);
            output["scaleModifier"] = GeneratedInteger(source, "scaleModifier", 0, -100, 100);
            output["colorHue"] = GeneratedInteger(source, "colorHue", 0, 0, 255);
            output["colorSaturation"] = GeneratedInteger(source, "colorSaturation", 0, -100, 100);
            output["jellyStrength"] = GeneratedInteger(source, "jellyStrength", 0, 0, 255);
            const Json* blueprint = Member(source, "isBlueprint");
            output["isBlueprint"] = blueprint && blueprint->is_boolean() ? blueprint->get<bool>() : false;

            const Json* children = Member(source, "children");
            if (children) {
                if (!children->is_array() || children->size() > 40) return false;
                for (const Json& child : *children) {
                    Json safe;
                    if (!SafeGeneratedItem(child, safe, allowed, depth + 1, total)) return false;
                    output["children"].push_back(std::move(safe));
                }
            }

            const Json* stuck = Member(source, "stuckChildren");
            if (stuck) {
                if (!stuck->is_array() || stuck->size() > 60) return false;
                for (const Json& child : *stuck) {
                    if (!child.is_object()) return false;
                    const Json* item = Member(child, "item");
                    Json safeItem;
                    if (!item || !SafeGeneratedItem(*item, safeItem, allowed, depth + 1, total)) return false;
                    Json pos, rot, posePos, poseRot;
                    if (!SafeGeneratedVector(Member(child, "pos"), 3, 8.0, pos) ||
                        !SafeGeneratedVector(Member(child, "rot"), 4, 1.5, rot) ||
                        !SafeGeneratedVector(Member(child, "posePos"), 3, 8.0, posePos) ||
                        !SafeGeneratedVector(Member(child, "poseRot"), 4, 1.5, poseRot)) return false;
                    const int parent = GeneratedInteger(child, "subParentID", 0, 0, 64);
                    const Json* dynamic = Member(child, "wasDynamicStuck");
                    const bool wasDynamic = dynamic && dynamic->is_boolean() ? dynamic->get<bool>() : false;
                    output["stuckChildren"].push_back({
                        {"item", std::move(safeItem)},
                        {"subParentID", parent},
                        {"pos", std::move(pos)},
                        {"rot", std::move(rot)},
                        {"posePos", std::move(posePos)},
                        {"poseRot", std::move(poseRot)},
                        {"wasDynamicStuck", wasDynamic}
                    });
                }
            }
            return true;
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

        constexpr std::size_t kMaxRecoveryBytes = 64 * 1024 * 1024;

        std::filesystem::path RecoveryFolder() { return Config::Folder() / "recovery"; }

        std::string ManagedText(MonoString* value) { return value ? value->str() : ""; }

        Json Floats(BNM::Structures::Mono::Array<float>* values) {
            Json result = Json::array();
            for (std::size_t i = 0; values && i < values->GetCapacity(); ++i) result.push_back(values->GetData()[i]);
            return result;
        }

        Json WriteItem(const ApiUserLoadoutItem& item);

        Json WriteStuckChild(const ApiUserLoadoutStuckChild& child) {
            return {
                {"item", WriteItem(child.item)},
                {"subParentID", child.subParentID},
                {"pos", Floats(child.pos)},
                {"rot", Floats(child.rot)},
                {"posePos", Floats(child.posePos)},
                {"poseRot", Floats(child.poseRot)},
                {"wasDynamicStuck", static_cast<bool>(child.wasDynamicStuck)}
            };
        }

        Json WriteItem(const ApiUserLoadoutItem& item) {
            Json children = Json::array();
            Json stuck = Json::array();
            for (std::size_t i = 0; item.children && i < item.children->GetCapacity(); ++i) {
                children.push_back(WriteItem(item.children->GetData()[i]));
            }
            for (std::size_t i = 0; item.stuckChildren && i < item.stuckChildren->GetCapacity(); ++i) {
                stuck.push_back(WriteStuckChild(item.stuckChildren->GetData()[i]));
            }
            return {
                {"itemID", ManagedText(item.itemID)},
                {"jsonData", ManagedText(item.jsonData)},
                {"stashPos", item.stashPos},
                {"children", children},
                {"stuckChildren", stuck},
                {"grabPos", Floats(item.grabPos)},
                {"grabRot", Floats(item.grabRot)},
                {"state", item.state},
                {"ammo", item.ammo},
                {"isBlueprint", static_cast<bool>(item.isBlueprint)},
                {"scaleModifier", item.scaleModifier},
                {"colorHue", item.colorHue},
                {"colorSaturation", item.colorSaturation},
                {"jellyStrength", item.jellyStrength},
                {"customState", ManagedText(item.customState)}
            };
        }

        bool ReadVector(const Json* value, Vector3& result) {
            if (!value || !value->is_array() || value->size() != 3) return false;
            for (const Json& part : *value) if (!part.is_number() || !std::isfinite(part.get<double>())) return false;
            result = Vector3(value->at(0).get<float>(), value->at(1).get<float>(), value->at(2).get<float>());
            return true;
        }

        bool ReadRotation(const Json* value, Quaternion& result) {
            if (!value || !value->is_array() || value->size() != 4) return false;
            for (const Json& part : *value) if (!part.is_number() || !std::isfinite(part.get<double>())) return false;
            result.x = value->at(0).get<float>();
            result.y = value->at(1).get<float>();
            result.z = value->at(2).get<float>();
            result.w = value->at(3).get<float>();
            return true;
        }

        bool SpawnRecoveryEntry(const Json& entry, int version, std::string& problem, ::Component** spawnedItem) {
            const Json* rootJson = Member(entry, "rootItem");
            const Json* positionJson = Member(entry, "position");
            const Json* rotationJson = Member(entry, "rotation");
            if (!rootJson || !rootJson->is_object() || !Member(*rootJson, "itemID")) {
                problem = "A saved item has no valid invention data";
                return false;
            }

            Vector3 position;
            Quaternion rotation{};
            if (!ReadVector(positionJson, position) || !ReadRotation(rotationJson, rotation)) {
                problem = "A saved item has an invalid position or rotation";
                return false;
            }

            const std::string id = StringValue(*rootJson, "itemID");
            if (id.empty() || !LayoutSupported()) {
                problem = "The saved item format is not supported by this game version";
                return false;
            }

            static BNM::Method<ApiUserLoadoutItem> parse = Find("GoopInventionPreviewBuilder").GetMethod("ParseLoadoutItemJson", 1);
            static BNM::Method<void> load = StateType().GetMethod("FromAPI", {"apiItem", "version", "loadGrabInfo", "isNestedItem", "ignoreAllowSaveFlag"});
            static BNM::Method<Il2CppObject*> stateOf = TempRootType().GetMethod("get_state", 0);
            static BNM::Method<void> apply = ItemType().GetMethod("Deserialize", 5);
            if (!parse.IsValid() || !load.IsValid() || !stateOf.IsValid() || !apply.IsValid()) {
                problem = "The game's existing invention restore methods are unavailable";
                return false;
            }

            const std::string rootText = rootJson->dump();
            ApiUserLoadoutItem saved{};
            const BNM::Exception parseException = BNM::TryInvoke([&] {
                saved = parse(BNM::CreateMonoString(rootText));
            });
            if (parseException.IsValid() || !saved.itemID) {
                problem = "The game's parser could not read a saved item";
                return false;
            }

            Il2CppObject* nothing = nullptr;
            Il2CppObject* stateRoot = TempRootType().CreateNewObjectParameters(nothing);
            if (!stateRoot) {
                problem = "Could not create the game's saved item state";
                return false;
            }

            auto stateHold = std::make_unique<LiveState>();
            stateHold->root.Set(stateRoot);
            Il2CppObject* state = stateOf[stateRoot]();
            if (!state) {
                problem = "The game's saved item state is unavailable";
                return false;
            }

            const BNM::Exception loadException = BNM::TryInvoke([&] {
                load[state](saved, version, false, false, true);
            });
            if (loadException.IsValid()) {
                problem = "The game's item state loader rejected this saved item";
                return false;
            }

            InventionSpawnScope preserveItems;
            Il2CppObject* networkObject = SpawnItem(id, position, rotation);
            if (!networkObject) {
                problem = "The game could not spawn this saved item";
                return false;
            }

            auto* spawned = reinterpret_cast<::Component*>(networkObject);
            ::Component* item = spawned->GetComponent(ItemType().GetMonoType());
            if (!item || !item->Alive()) item = spawned->GetComponentInChildren(ItemType().GetMonoType(), true);
            if (!item || !item->Alive()) {
                problem = "The spawned object has no GrabbableItem component";
                return false;
            }

            const BNM::Exception applyException = BNM::TryInvoke([&] {
                apply[item](state, false, false, false, false);
            });
            if (applyException.IsValid()) {
                problem = "The game could not restore the saved item's invention contents";
                return false;
            }

            ItemMods::Hold(spawned, true);
            stateHold->item.Set(item);
            liveStates.push_back(std::move(stateHold));
            Prune();
            if (spawnedItem) *spawnedItem = item;
            return true;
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

    std::string CaptureRecovery() {
        if (!player || !player->Head()) return "Join a lobby before saving its items for recovery.";
        if (!LayoutSupported()) return "This game version does not expose the item serializer needed for recovery.";

        static BNM::Method<ApiUserLoadoutItem> serialize = ItemType().GetMethod("Serialize", 8);
        static BNM::Method<Il2CppObject*> getRoot = Find("GrabbableObject").GetMethod("get_rootGrabbable", 0);
        static BNM::Method<bool> tryGetItem = Find("GrabbableItemUtils").GetMethod("TryGetGrabbableItem", 2);
        if (!serialize.IsValid() || !getRoot.IsValid() || !tryGetItem.IsValid()) {
            return "The game does not expose all of the item recovery methods.";
        }

        Json items = Json::array();
        std::unordered_set<Il2CppObject*> seen;
        try {
            for (UnityObject* object : Objects(Find("GrabbableObject"))) {
                auto* current = reinterpret_cast<::Component*>(object);
                if (!current || !current->Alive()) continue;

                Il2CppObject* rootObject = getRoot[static_cast<void*>(current)]();
                if (!rootObject || !seen.insert(rootObject).second) continue;

                auto* rootComponent = reinterpret_cast<::Component*>(rootObject);
                if (!rootComponent || !rootComponent->Alive()) continue;
                ::Transform* transform = rootComponent->GetTransform();
                if (!transform || !transform->Alive()) continue;

                Il2CppObject* itemObject = nullptr;
                if (!tryGetItem(rootObject, &itemObject) || !itemObject) continue;

                const ApiUserLoadoutItem saved = serialize[itemObject](false, false, 0, 0, false, nullptr, true, false);
                Json rootItem = WriteItem(saved);
                if (StringValue(rootItem, "itemID").empty()) continue;

                const Vector3 position = transform->GetPosition();
                const Quaternion rotation = transform->GetRotation();
                items.push_back({
                    {"rootItem", std::move(rootItem)},
                    {"position", {position.x, position.y, position.z}},
                    {"rotation", {rotation.x, rotation.y, rotation.z, rotation.w}}
                });
            }
        } catch (const std::exception& error) {
            return "I could not finish saving the lobby: " + std::string(error.what());
        } catch (...) {
            return "I could not finish saving the lobby because the game returned an error.";
        }

        if (items.empty()) return "I couldn't find any recoverable items or inventions in this lobby.";

        const auto now = std::chrono::system_clock::now();
        const std::time_t stamp = std::chrono::system_clock::to_time_t(now);
        std::tm local{};
        localtime_r(&stamp, &local);
        char timeText[32]{};
        std::strftime(timeText, sizeof(timeText), "%Y-%m-%d_%H-%M-%S", &local);

        const Json document = {
            {"version", 1},
            {"capturedAt", timeText},
            {"items", std::move(items)}
        };
        const std::string content = document.dump(-1, ' ', false, Json::error_handler_t::replace);
        if (content.size() > kMaxRecoveryBytes) return "The recovery file would be too large to save safely.";

        std::error_code error;
        std::filesystem::create_directories(RecoveryFolder(), error);
        if (error) return "I couldn't create the Recovery folder.";

        std::string filename = std::string("Lobby_") + timeText + ".json";
        std::filesystem::path path = RecoveryFolder() / filename;
        for (int suffix = 2; std::filesystem::exists(path, error); ++suffix) {
            filename = std::string("Lobby_") + timeText + "_" + std::to_string(suffix) + ".json";
            path = RecoveryFolder() / filename;
            error.clear();
        }

        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        if (!stream) return "I couldn't write the lobby recovery file.";
        stream << content;
        stream.close();
        if (!stream) {
            std::filesystem::remove(path, error);
            return "The lobby recovery file could not be saved completely.";
        }

        const std::size_t savedCount = document["items"].size();
        recoveryTasks.clear();
        recoveryRoom.clear();
        recoveryInitialTotal = 0;
        recoveryInitialSucceeded = 0;
        recoveryFinishedNotified = false;
        nextRecoveryCheck = 0.0;
        nextRecoveryNotice = 0.0;
        const int cleanupCount = Prefabs::CleanRoom();
        if (cleanupCount <= 0) {
            return "Saved " + std::to_string(savedCount) + " lobby items and inventions, but the game could not start room cleanup.";
        }
        return "Saved " + std::to_string(savedCount) + " lobby items and inventions, then started removing all " +
               std::to_string(cleanupCount) + " lobby items.";
    }

    std::vector<RecoveryFile> RecoveryFiles() {
        std::vector<RecoveryFile> result;
        std::error_code error;
        std::filesystem::create_directories(RecoveryFolder(), error);
        error.clear();
        for (std::filesystem::directory_iterator it(RecoveryFolder(), error), end; !error && it != end; it.increment(error)) {
            if (!it->is_regular_file(error) || it->path().extension() != ".json") continue;
            const std::uintmax_t size = std::filesystem::file_size(it->path(), error);
            if (error || size == 0 || size > kMaxRecoveryBytes) {
                error.clear();
                continue;
            }
            std::ifstream stream(it->path(), std::ios::binary);
            if (!stream) continue;
            const Json document = Json::parse(stream, nullptr, false);
            if (!document.is_object() || !document.contains("items") || !document["items"].is_array()) continue;
            result.push_back({it->path().filename().string(), document["items"].size()});
        }
        std::sort(result.begin(), result.end(), [](const RecoveryFile& left, const RecoveryFile& right) { return left.name > right.name; });
        return result;
    }

    void ShowRecoveryFolder() {
        std::error_code error;
        std::filesystem::create_directories(RecoveryFolder(), error);
        Runtime::Notify("Lobby Recovery Folder", error ? "Could not create " + RecoveryFolder().string() : RecoveryFolder().string());
    }

    void Recover(const std::string& name) {
        const std::filesystem::path filename(name);
        std::string extension = filename.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (filename.filename() != filename || extension != ".json") {
            Runtime::Notify("Recovery", "Choose a saved .json recovery file from the list");
            return;
        }
        const std::filesystem::path path = RecoveryFolder() / filename;
        std::error_code error;
        const std::uintmax_t size = std::filesystem::file_size(path, error);
        if (error || size == 0 || size > kMaxRecoveryBytes) {
            Runtime::Notify("Recovery", "The recovery file is missing, empty, or too large");
            return;
        }

        try {
            std::ifstream stream(path, std::ios::binary);
            if (!stream) {
                Runtime::Notify("Recovery", "Could not read " + name);
                return;
            }
            const Json document = Json::parse(stream);
            const Json* list = Member(document, "items");
            if (!list || !list->is_array() || list->empty()) {
                Runtime::Notify("Recovery", "This file has no saved items");
                return;
            }
            if (!player || !player->Head()) {
                Runtime::Notify("Recovery", "Join a lobby before starting recovery");
                return;
            }

            const std::string room = Room::Code();
            if (room.empty()) {
                Runtime::Notify("Recovery", "The lobby connection is still starting. Try again in a moment.");
                return;
            }

            const int version = ItemVersion(document);
            std::vector<std::unique_ptr<RecoveryTask>> tasks;
            tasks.reserve(list->size());
            for (const Json& entry : *list) {
                const Json* root = Member(entry, "rootItem");
                Vector3 position;
                Quaternion rotation{};
                if (!root || !root->is_object() || !ReadVector(Member(entry, "position"), position) || !ReadRotation(Member(entry, "rotation"), rotation)) continue;
                auto task = std::make_unique<RecoveryTask>();
                task->entry = entry;
                task->version = version;
                tasks.push_back(std::move(task));
            }
            if (tasks.empty()) {
                Runtime::Notify("Recovery", "No valid saved items were found in this file");
                return;
            }

            recoveryTasks = std::move(tasks);
            recoveryRoom = room;
            nextRecoverySpawn = Runtime::Now();
            recoveryInitialTotal = recoveryTasks.size();
            recoveryInitialSucceeded = 0;
            recoveryFinishedNotified = false;
            nextRecoveryCheck = Runtime::Now();
            nextRecoveryNotice = 0.0;
            Runtime::Notify("Recovery Started", "Queued " + std::to_string(recoveryInitialTotal) +
                            " items and inventions. Restoring about one per second; missing items will be retried.");
        } catch (const std::exception& exception) {
            Runtime::Notify("Recovery", "Could not load this recovery file: " + std::string(exception.what()));
        } catch (...) {
            Runtime::Notify("Recovery", "Could not load this recovery file");
        }
    }

    void Tick() {
        if (recoveryTasks.empty()) return;

        const double now = Runtime::Now();
        const std::string room = Room::Code();
        if (!recoveryRoom.empty() && !room.empty() && room != recoveryRoom) {
            recoveryTasks.clear();
            recoveryRoom.clear();
            recoveryInitialTotal = 0;
            recoveryInitialSucceeded = 0;
            recoveryFinishedNotified = false;
            nextRecoveryCheck = 0.0;
            nextRecoveryNotice = 0.0;
            Runtime::Notify("Recovery", "Auto-recovery stopped because you changed lobbies.");
            return;
        }
        if (!player || !player->Head() || room.empty()) return;

        if (now >= nextRecoveryCheck) {
            nextRecoveryCheck = now + 0.5;
            for (const std::unique_ptr<RecoveryTask>& holder : recoveryTasks) {
                RecoveryTask& task = *holder;
                if (task.paused) {
                    if (now >= task.retryAt) {
                        task.paused = false;
                        task.pending = true;
                        task.failures = 0;
                    }
                    continue;
                }
                if (task.pending || !task.initialDone || now - task.spawnedAt < 3.0) continue;

                ::Component* item = task.item.Get();
                if (!item || !item->Alive() || !Prefabs::Exists(item)) {
                    task.item.Set(nullptr);
                    task.pending = true;
                    task.failures = 0;
                    task.retryAt = now + 1.5;
                    task.spawnedAt = 0.0;
                    if (now >= nextRecoveryNotice) {
                        Runtime::Notify("Recovery Repair", "A saved item disappeared. Queued it to spawn back.");
                        nextRecoveryNotice = now + 3.0;
                    }
                }
            }
        }

        if (now < nextRecoverySpawn) return;

        auto next = std::find_if(recoveryTasks.begin(), recoveryTasks.end(), [now](const std::unique_ptr<RecoveryTask>& holder) {
            const RecoveryTask& task = *holder;
            return task.pending && !task.paused && now >= task.retryAt;
        });
        if (next != recoveryTasks.end()) {
            RecoveryTask& task = **next;
            std::string problem;
            ::Component* spawnedItem = nullptr;
            if (SpawnRecoveryEntry(task.entry, task.version, problem, &spawnedItem)) {
                task.item.Set(spawnedItem);
                task.spawnedAt = now;
                task.pending = false;
                task.paused = false;
                task.failures = 0;
                if (!task.initialSucceeded) {
                    task.initialSucceeded = true;
                    ++recoveryInitialSucceeded;
                }
                if (!task.initialDone) task.initialDone = true;
                if (task.spawnedAt > 0.0 && task.initialDone && recoveryFinishedNotified && now >= nextRecoveryNotice) {
                    Runtime::Notify("Recovery Repair", "A missing item or invention was restored.");
                    nextRecoveryNotice = now + 3.0;
                }
            } else {
                ++task.failures;
                if (!task.initialDone && task.failures >= 3) task.initialDone = true;
                if (task.failures >= 3) {
                    task.pending = false;
                    task.paused = true;
                    task.retryAt = now + 10.0;
                    if (now >= nextRecoveryNotice) {
                        Runtime::Notify("Recovery Retry", "An item failed three times. It will be tried again in 10 seconds. " + problem);
                        nextRecoveryNotice = now + 3.0;
                    }
                } else {
                    task.retryAt = now + (task.failures * 2.0);
                }
            }
            nextRecoverySpawn = now + 1.0;
        } else {
            nextRecoverySpawn = now + 0.5;
        }

        if (!recoveryFinishedNotified &&
            std::all_of(recoveryTasks.begin(), recoveryTasks.end(), [](const std::unique_ptr<RecoveryTask>& task) { return task->initialDone; })) {
            recoveryFinishedNotified = true;
            Runtime::Notify("Recovery Finished", "Restored " + std::to_string(recoveryInitialSucceeded) + " of " +
                            std::to_string(recoveryInitialTotal) + " saved roots. Auto-repair remains active in this lobby.");
        }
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

    std::string SpawnGenerated(const std::string& name, const std::string& rootJson) {
        try {
            if (!LayoutSupported()) return {};
            const Json parsed = Json::parse(rootJson, nullptr, false);
            if (!parsed.is_object()) return {};
            const Json* root = Member(parsed, "rootItem");
            if (!root || !root->is_object()) return {};

            const std::unordered_set<std::string> allowed(Data::items.begin(), Data::items.end());
            Json safeRoot;
            std::size_t total = 0;
            if (!SafeGeneratedItem(*root, safeRoot, allowed, 0, total) || total < 2) return {};
            if (safeRoot["stuckChildren"].empty() && safeRoot["children"].empty()) return {};

            std::string label;
            for (unsigned char ch : name) {
                if (std::isalnum(ch) || ch == ' ' || ch == '-' || ch == '_') label.push_back(static_cast<char>(ch));
                if (label.size() >= 48) break;
            }
            while (!label.empty() && std::isspace(static_cast<unsigned char>(label.back()))) label.pop_back();
            if (label.empty()) label = "AI Invention";

            std::error_code error;
            std::filesystem::create_directories(Folder(), error);
            if (error) return {};
            static unsigned long long serial = 0;
            std::string filename;
            std::filesystem::path path;
            do {
                filename = "Blood Bot AI - " + label + " - " +
                           std::to_string(static_cast<unsigned long long>(Runtime::Now() * 1000.0)) + "-" +
                           std::to_string(serial++) + ".json";
                path = Folder() / filename;
            } while (std::filesystem::exists(path, error) && !error);
            if (error) return {};

            const Json document = {{"version", ItemVersion(parsed)}, {"rootItem", std::move(safeRoot)}};
            const std::string bytes = document.dump();
            if (bytes.empty() || bytes.size() > kMaxFileBytes) return {};
            std::ofstream stream(path, std::ios::binary | std::ios::trunc);
            if (!stream) return {};
            stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            stream.close();
            if (!stream) {
                std::filesystem::remove(path, error);
                return {};
            }
            Spawn(filename);
            return label;
        } catch (const std::exception& error) {
            Runtime::Notify("Blood Bot AI", "Could not save the generated invention: " + std::string(error.what()));
            return {};
        } catch (...) {
            Runtime::Notify("Blood Bot AI", "Could not save the generated invention");
            return {};
        }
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
