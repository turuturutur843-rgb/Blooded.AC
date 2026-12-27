#pragma once

#include <cmath>
#include <cstdint>
#include <exception>
#include <functional>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#define BLOODEDVR_API_VERSION 1u

#if defined(_WIN32)
#define BLOODEDVR_EXPORT extern "C" __declspec(dllexport)
#else
#define BLOODEDVR_EXPORT extern "C" __attribute__((visibility("default")))
#endif

extern "C" {
struct BloodedVRVec3 {
    float x, y, z;
};

struct BloodedVRQuat {
    float x, y, z, w;
};

struct BloodedVRPose {
    BloodedVRVec3 position;
    BloodedVRQuat rotation;
};

struct BloodedVRHit {
    BloodedVRVec3 point;
    BloodedVRVec3 normal;
    float distance;
};

struct BloodedVRInput {
    std::uint32_t held;
    std::uint32_t pressed;
    float leftX, leftY;
    float rightX, rightY;
};

struct BloodedVRPlayer {
    char name[64];
    BloodedVRVec3 position;
    float distance;
};

struct BloodedVRColor {
    float r, g, b;
};

struct BloodedVRPluginInfo {
    std::uint32_t api;
    const char* name;
    const char* version;
    const char* author;
};

typedef void (*BloodedVRCallback)(void* data);

struct BloodedVRApi {
    std::uint32_t version;
    std::uint32_t size;
    void* plugin;

    void* (*addToggle)(void* plugin, const char* name, const char* about, BloodedVRCallback tick, BloodedVRCallback on, BloodedVRCallback off, void* data);
    void* (*addButton)(void* plugin, const char* name, const char* about, BloodedVRCallback press, void* data);
    void* (*addSwitch)(void* plugin, const char* label, int on);
    void* (*addNumber)(void* plugin, const char* label, float value, float low, float high, float step);
    void* (*addChoice)(void* plugin, const char* label, const char* const* options, int count, int picked);
    float (*getSetting)(void* setting);
    void (*setSetting)(void* setting, float value);
    int (*isOn)(void* mod);
    void (*setOn)(void* mod, int on);

    void (*notify)(void* plugin, const char* text);
    void (*log)(void* plugin, const char* text);
    const char* (*folder)(void* plugin);
    double (*now)();
    float (*delta)();

    int (*ready)();
    int (*input)(BloodedVRInput* out);
    int (*head)(BloodedVRPose* out);
    int (*hand)(int left, BloodedVRPose* out);
    int (*velocity)(BloodedVRVec3* out);
    void (*setVelocity)(BloodedVRVec3 value);
    void (*teleport)(BloodedVRVec3 position);
    int (*raycast)(BloodedVRVec3 from, BloodedVRVec3 direction, float distance, BloodedVRHit* out);
    int (*spawnItem)(const char* id, BloodedVRVec3 position, BloodedVRQuat rotation, BloodedVRVec3 velocity);
    int (*playerCount)();
    int (*player)(int index, BloodedVRPlayer* out);
    void (*label)(void* plugin, const char* text, BloodedVRVec3 position, float size, BloodedVRColor color);
    void (*beam)(BloodedVRVec3 from, BloodedVRVec3 to, float width, BloodedVRColor color);
    void (*vibrate)(int left, float strength, float seconds);
    void* (*gameSymbol)(const char* name);
};
}

inline BloodedVRVec3 operator+(BloodedVRVec3 a, BloodedVRVec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline BloodedVRVec3 operator-(BloodedVRVec3 a, BloodedVRVec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline BloodedVRVec3 operator*(BloodedVRVec3 a, float amount) { return {a.x * amount, a.y * amount, a.z * amount}; }

namespace bloodedvr {
    using Vec3 = BloodedVRVec3;
    using Quat = BloodedVRQuat;
    using Pose = BloodedVRPose;
    using Hit = BloodedVRHit;
    using Player = BloodedVRPlayer;
    using Color = BloodedVRColor;

    enum Button : std::uint32_t {
        A = 1u << 0,
        B = 1u << 1,
        X = 1u << 2,
        Y = 1u << 3,
        LeftGrip = 1u << 4,
        RightGrip = 1u << 5,
        LeftTrigger = 1u << 6,
        RightTrigger = 1u << 7,
        LeftStick = 1u << 8,
        RightStick = 1u << 9,
    };

    inline const BloodedVRApi* api = nullptr;

    inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    inline float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }

    inline Vec3 Turn(Quat q, Vec3 v) {
        const Vec3 axis{q.x, q.y, q.z};
        const Vec3 twist = Cross(axis, v) * 2.0f;
        return v + twist * q.w + Cross(axis, twist);
    }

    inline Vec3 Forward(const Pose& pose) { return Turn(pose.rotation, {0.0f, 0.0f, 1.0f}); }
    inline Vec3 Up(const Pose& pose) { return Turn(pose.rotation, {0.0f, 1.0f, 0.0f}); }
    inline Vec3 Right(const Pose& pose) { return Turn(pose.rotation, {1.0f, 0.0f, 0.0f}); }

    inline void Notify(const std::string& text) { api->notify(api->plugin, text.c_str()); }
    inline void Log(const std::string& text) { api->log(api->plugin, text.c_str()); }
    inline std::string Folder() { return api->folder(api->plugin); }
    inline double Now() { return api->now(); }
    inline float Delta() { return api->delta(); }
    inline bool Ready() { return api->ready() != 0; }

    inline BloodedVRInput Input() {
        BloodedVRInput input{};
        api->input(&input);
        return input;
    }

    inline bool Held(Button button) { return (Input().held & button) != 0; }
    inline bool Pressed(Button button) { return (Input().pressed & button) != 0; }

    inline Pose Head() {
        Pose pose{{0, 0, 0}, {0, 0, 0, 1}};
        api->head(&pose);
        return pose;
    }

    inline Pose Hand(bool left) {
        Pose pose{{0, 0, 0}, {0, 0, 0, 1}};
        api->hand(left ? 1 : 0, &pose);
        return pose;
    }

    inline Pose LeftHand() { return Hand(true); }
    inline Pose RightHand() { return Hand(false); }

    inline Vec3 Velocity() {
        Vec3 value{0, 0, 0};
        api->velocity(&value);
        return value;
    }

    inline void SetVelocity(Vec3 value) { api->setVelocity(value); }
    inline void AddVelocity(Vec3 value) { api->setVelocity(Velocity() + value); }
    inline void Teleport(Vec3 position) { api->teleport(position); }

    inline std::optional<Hit> Raycast(Vec3 from, Vec3 direction, float distance = 100.0f) {
        Hit hit{};
        if (!api->raycast(from, direction, distance, &hit)) return std::nullopt;
        return hit;
    }

    inline bool SpawnItem(const std::string& id, Vec3 position, Vec3 velocity = {0, 0, 0}, Quat rotation = {0, 0, 0, 1}) {
        return api->spawnItem(id.c_str(), position, rotation, velocity) != 0;
    }

    inline std::vector<Player> Players() {
        std::vector<Player> list;
        const int count = api->playerCount();
        for (int i = 0; i < count; ++i) {
            Player entry{};
            if (api->player(i, &entry)) list.push_back(entry);
        }
        return list;
    }

    inline void Label(const std::string& text, Vec3 position, float size = 0.1f, Color color = {1, 1, 1}) {
        api->label(api->plugin, text.c_str(), position, size, color);
    }

    inline void Beam(Vec3 from, Vec3 to, float width = 0.02f, Color color = {1, 1, 1}) { api->beam(from, to, width, color); }
    inline void Vibrate(bool left, float strength = 0.5f, float seconds = 0.1f) { api->vibrate(left ? 1 : 0, strength, seconds); }

    template <typename Function>
    Function GameSymbol(const char* name) { return reinterpret_cast<Function>(api->gameSymbol(name)); }

    namespace detail {
        struct Mod {
            void* handle = nullptr;
            std::string name;
            std::function<void()> tick;
            std::function<void()> on;
            std::function<void()> off;
        };

        inline void Fail(Mod& mod, const char* why) {
            Notify(mod.name + " stopped: " + why);
            if (mod.handle) api->setOn(mod.handle, 0);
        }

        inline void Run(Mod& mod, const std::function<void()>& call) {
            if (!call) return;
            try {
                call();
            } catch (const std::exception& error) {
                Fail(mod, error.what());
            } catch (...) {
                Fail(mod, "unknown error");
            }
        }

        inline void Tick(void* data) { Run(*static_cast<Mod*>(data), static_cast<Mod*>(data)->tick); }
        inline void On(void* data) { Run(*static_cast<Mod*>(data), static_cast<Mod*>(data)->on); }
        inline void Off(void* data) { Run(*static_cast<Mod*>(data), static_cast<Mod*>(data)->off); }
    }

    class Toggle {
    public:
        Toggle(const std::string& name, const std::string& about) : mod(new detail::Mod{}) {
            mod->name = name;
            mod->handle = api->addToggle(api->plugin, name.c_str(), about.c_str(), detail::Tick, detail::On, detail::Off, mod);
        }

        Toggle& OnTick(std::function<void()> call) {
            mod->tick = std::move(call);
            return *this;
        }

        Toggle& OnEnable(std::function<void()> call) {
            mod->on = std::move(call);
            return *this;
        }

        Toggle& OnDisable(std::function<void()> call) {
            mod->off = std::move(call);
            return *this;
        }

        bool IsOn() const { return mod->handle && api->isOn(mod->handle); }
        void Set(bool on) const {
            if (mod->handle) api->setOn(mod->handle, on ? 1 : 0);
        }

    private:
        detail::Mod* mod;
    };

    inline void AddButton(const std::string& name, const std::string& about, std::function<void()> press) {
        auto* mod = new detail::Mod{};
        mod->name = name;
        mod->tick = std::move(press);
        api->addButton(api->plugin, name.c_str(), about.c_str(), detail::Tick, mod);
    }

    class Switch {
    public:
        Switch(const std::string& label, bool on) : handle(api->addSwitch(api->plugin, label.c_str(), on ? 1 : 0)), fallback(on) {}
        operator bool() const { return handle ? api->getSetting(handle) > 0.5f : fallback; }

    private:
        void* handle;
        bool fallback;
    };

    class Number {
    public:
        Number(const std::string& label, float value, float low, float high, float step)
            : handle(api->addNumber(api->plugin, label.c_str(), value, low, high, step)), fallback(value) {}
        operator float() const { return handle ? api->getSetting(handle) : fallback; }

    private:
        void* handle;
        float fallback;
    };

    class Choice {
    public:
        Choice(const std::string& label, std::initializer_list<const char*> options, int picked = 0)
            : handle(api->addChoice(api->plugin, label.c_str(), options.begin(), static_cast<int>(options.size()), picked)), fallback(picked) {}
        int Picked() const { return handle ? static_cast<int>(api->getSetting(handle)) : fallback; }

    private:
        void* handle;
        int fallback;
    };
}

#define BLOODEDVR_PLUGIN(pluginName, pluginVersion, pluginAuthor)                                      \
    static void BloodedVRPluginBody();                                                                 \
    BLOODEDVR_EXPORT const BloodedVRPluginInfo* bloodedvr_plugin_info() {                                      \
        static const BloodedVRPluginInfo info{BLOODEDVR_API_VERSION, pluginName, pluginVersion, pluginAuthor}; \
        return &info;                                                                              \
    }                                                                                              \
    BLOODEDVR_EXPORT int bloodedvr_plugin_start(const BloodedVRApi* host) {                                    \
        if (!host || host->version < BLOODEDVR_API_VERSION || host->size < sizeof(BloodedVRApi)) return 0; \
        bloodedvr::api = host;                                                                         \
        try {                                                                                      \
            BloodedVRPluginBody();                                                                     \
        } catch (...) {                                                                            \
            return 0;                                                                              \
        }                                                                                          \
        return 1;                                                                                  \
    }                                                                                              \
    static void BloodedVRPluginBody()
