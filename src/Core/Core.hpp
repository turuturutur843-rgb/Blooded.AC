#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace BloodedVR {
    enum class SettingKind { Toggle, Integer, Decimal, Choice };

    struct Setting {
        std::string key;
        std::string label;
        std::string group;
        SettingKind kind;
        float minimum;
        float maximum;
        float step;
        float fallback;
        std::vector<std::string> options;
        std::atomic<float> value;
        double lastStep = 0.0;
        int lastDirection = 0;
        int streak = 0;

        Setting(std::string key, std::string label, std::string group, SettingKind kind,
                float fallback, float minimum, float maximum, float step,
                std::vector<std::string> options = {});

        bool On() const { return value.load() > 0.5f; }
        int Int() const { return static_cast<int>(value.load()); }
        float Float() const { return value.load(); }
        void Set(float next);
        void Step(int direction);
        std::string Text() const;
    };

    enum class ModType { Togglable, Fixed };

    struct Mod {
        std::string name;
        std::string description;
        std::string category;
        ModType type = ModType::Togglable;
        std::function<void()> update;
        std::function<void()> onEnable;
        std::function<void()> onDisable;
        std::vector<std::string> incompatible;
        std::function<bool()> supported;
        std::function<bool()> shown;
        std::string missing = "Not in this game version";
        std::atomic<bool> available{true};
        std::atomic<bool> enabled{false};
        std::atomic<bool> favourite{false};
        std::atomic<bool> resting{false};
        bool always = false;
        bool spared = false;
        bool remembered = true;

        bool Shown() const { return !shown || shown(); }
    };

    struct PlayerEntry {
        std::string name;
        std::uint32_t id = 0;
        float distance;
        float position[3];
        int menuRole = -1;
    };

    struct Toast {
        std::string title;
        std::string message;
        double created;
    };

    namespace Registry {
        const std::vector<std::unique_ptr<Setting>>& Settings();
        const std::vector<std::unique_ptr<Mod>>& Mods();
        const std::vector<std::string>& Categories();
        const std::vector<std::string>& SettingGroups();
        Mod& AddToggle(std::string category, std::string name, std::string description,
                       std::function<void()> update,
                       std::function<void()> onEnable = {},
                       std::function<void()> onDisable = {},
                       std::vector<std::string> incompatible = {});
        Mod& AddButton(std::string category, std::string name, std::string description,
                       std::function<void()> action);
        Setting& AddSetting(std::unique_ptr<Setting> setting);
    }

    namespace Runtime {
        void Post(std::function<void()> task);
        void Press(Mod& mod);
        void SetEnabled(Mod& mod, bool enabled, bool notify);
        void DisableAll();
        void CheckSupport();
        void Tick();
        void Notify(const std::string& title, const std::string& message);
        std::vector<Toast> Toasts();
        void SetPlayers(std::vector<PlayerEntry> players);
        std::vector<PlayerEntry> Players();
        double Now();
        bool Locked();
        void SetLocked(bool locked);
        bool Paused();
        void SetPaused(bool paused);
        void SetPaused(bool paused, bool spare);
    }

    namespace Config {
        const std::filesystem::path& Folder();
        void MarkDirty();
        void Load(int preset);
        void Save(int preset);
        void Tick();
        void ResetLook();
        std::string MenuName();
        void SetMenuName(const std::string& name);
        std::string BotName();
        void SetBotName(const std::string& name);
        std::string Note(const std::string& key);
        void SetNote(const std::string& key, const std::string& text);
    }

    namespace Options {
        extern Setting& theme;
        extern Setting& menuStyle;
        extern Setting& panelDesign;
        extern Setting& placement;
        extern Setting& pointerSize;
        extern Setting& pointerReach;
        extern Setting& pointerHeight;
        extern Setting& handX;
        extern Setting& handY;
        extern Setting& handZ;
        extern Setting& handTilt;
        extern Setting& handTurn;
        extern Setting& handRoll;
        extern Setting& animateButtons;
        extern Setting& menuSound;
        extern Setting& pressSound;
        extern Setting& soundVolume;
        extern Setting& boardVolume;
        extern Setting& boardMic;
        extern Setting& boardHear;
        extern Setting& buttonSound;
        extern Setting& customColours;
        extern Setting& mainRed;
        extern Setting& mainGreen;
        extern Setting& mainBlue;
        extern Setting& secondRed;
        extern Setting& secondGreen;
        extern Setting& secondBlue;
        extern Setting& rainbow;
        extern Setting& rainbowSpeed;
        extern Setting& opacity;
        extern Setting& rounding;
        extern Setting& border;
        extern Setting& fontScale;

        extern Setting& layout;
        extern Setting& menuSize;
        extern Setting& buttonsPerPage;
        extern Setting& menuButton;
        extern Setting& rightHanded;
        extern Setting& docked;
        extern Setting& tooltips;
        extern Setting& rememberCategory;
        extern Setting& showFps;
        extern Setting& toggleMenu;
        extern Setting& holdRepeat;

        extern Setting& transition;
        extern Setting& transitionSpeed;
        extern Setting& openAnimation;
        extern Setting& haptics;
        extern Setting& hoverGlow;
        extern Setting& hoverTicks;
        extern Setting& menuAmbience;

        extern Setting& notifications;
        extern Setting& notificationTime;
        extern Setting& restoreMods;
        extern Setting& arrayList;

        extern Setting& flySpeed;
        extern Setting& flyBob;
        extern Setting& speedMultiplier;
        extern Setting& gravityType;
        extern Setting& wallStrength;
        extern Setting& pullStrength;
        extern Setting& armLength;
        extern Setting& playerSize;
        extern Setting& timeScale;
        extern Setting& dashStrength;
        extern Setting& walkSpeed;
        extern Setting& jumpStrength;
        extern Setting& airJumps;
        extern Setting& glideSpeed;
        extern Setting& glideSpan;

        extern Setting& homeTarget;
        extern Setting& rewindSpeed;

        extern Setting& platformShape;
        extern Setting& platformSize;
        extern Setting& platformInvisible;
        extern Setting& platformSticky;

        extern Setting& gunHand;
        extern Setting& gunOrigin;
        extern Setting& gunTilt;
        extern Setting& gunStyle;
        extern Setting& gunWidth;
        extern Setting& gunPointer;
        extern Setting& gunColour;

        extern Setting& espWidth;
        extern Setting& espRainbow;
        extern Setting& espRange;
        extern Setting& nightBrightness;
        extern Setting& lampBrightness;
        extern Setting& viewDistance;

        extern Setting& lootNameRange;
        extern Setting& radarRange;
        extern Setting& lootRange;
        extern Setting& quickButton;

        extern Setting& item;
        extern Setting& prefab;
        extern Setting& vfx;
        extern Setting& itemHue;
        extern Setting& itemSaturation;
        extern Setting& itemBrightness;
        extern Setting& itemSize;
        extern Setting& randomSmallest;
        extern Setting& randomLargest;
        extern Setting& itemAmount;
        extern Setting& launchSpeed;
        extern Setting& itemLimit;
        extern Setting& spawnSpeed;
        extern Setting& spawnAmount;
        extern Setting& projectile;
        extern Setting& projectileLimit;
        extern Setting& projectileLife;
        extern Setting& projectileSpeed;
        extern Setting& musicVolume;
        extern Setting& musicScale;
        extern Setting& musicKey;
        extern Setting& musicOctaves;
        extern Setting& songInstrument;
        extern Setting& songTempo;
        extern Setting& songRepeat;
        extern Setting& rockReplace;
        extern Setting& rockFill;
        extern Setting& rockSize;
        extern Setting& rockTurn;
        extern Setting& rockLetters;
        extern Setting& rockSpeed;
        extern Setting& giveawayBags;
        extern Setting& giveawayItems;
        extern Setting& giveawayKind;
        extern Setting& moneyWorth;
        extern Setting& stashDupeAmount;

        extern Setting& sellValue;

        extern Setting& ghostButton;
        extern Setting& fakeLag;
        extern Setting& spinSpeed;
        extern Setting& headTrick;
        extern Setting& blockKills;
        extern Setting& voiceKind;
        extern Setting& allowPushes;
        extern Setting& wingItem;
        extern Setting& wingColour;
        extern Setting& wingFeathers;
        extern Setting& wingSpan;
        extern Setting& wingSize;
        extern Setting& wingFlap;
        extern Setting& domainItem;
        extern Setting& domainColour;
        extern Setting& domainCount;
        extern Setting& domainRadius;
        extern Setting& domainSize;
        extern Setting& domainSpin;
        extern Setting& domainBackdrop;
        extern Setting& builderItem;
        extern Setting& builderColour;
        extern Setting& builderSize;
        extern Setting& builderGrid;
        extern Setting& builderLimit;
        extern Setting& builderSlot;
        extern Setting& builderRemove;
        extern Setting& holeRadius;
        extern Setting& holeCount;
        extern Setting& holeTime;
        extern Setting& holeBlast;
        extern Setting& strikeAmmo;
        extern Setting& strikePattern;
        extern Setting& strikeCount;
        extern Setting& strikeDelay;
        extern Setting& emoteButton;
        extern Setting& emoteHead;
        extern Setting& emoteTilt;
        extern Setting& emoteSounds;
        extern Setting& emoteHover;
        extern Setting& emoteHeight;
        extern Setting& showMenuUser;
        extern Setting& inventionStashable;
        extern Setting& showMyCrown;
        extern Setting& botVoice;
        extern Setting& botVoiceProvider;
        extern Setting& botHearMe;
        extern Setting& botTeleport;
        extern Setting& botBeef;
        extern Setting& botMost;
        extern Setting& botWait;

        extern Setting& hoverHeight;
        extern Setting& hoverSpeed;
        extern Setting& cleanMicNoise;
        extern Setting& cleanMicLevel;
        extern Setting& waterShape;
        extern Setting& waterTime;
        extern Setting& orbRange;
        extern Setting& orbCount;
        extern Setting& orbBlast;
        extern Setting& streamSpeed;
        extern Setting& streamPush;
        extern Setting& rainSize;
        extern Setting& rainSky;
        extern Setting& floodHeight;
        extern Setting& floodRadius;
        extern Setting& floodCount;
        extern Setting& floodSwim;
        extern Setting& floodMist;
        extern Setting& ballSize;
        extern Setting& ballSpeed;
        extern Setting& ballBlast;
        extern Setting& jutsuRange;
        extern Setting& jutsuPower;
        extern Setting& chidoriSpeed;
        extern Setting& cloneCount;
        extern Setting& swapFar;
        extern Setting& planetRocks;
        extern Setting& susanooColor;
        extern Setting& saiyanForm;
        extern Setting& saiyanPower;
        extern Setting& kiColor;
        extern Setting& beamLong;
        extern Setting& warpFar;
        extern Setting& kiRange;
        extern Setting& kiPower;
        extern Setting& hurtDamage;
        extern Setting& hurtKill;
        extern Setting& hurtRadius;
        extern Setting& launchForce;
        extern Setting& launchRepeat;
        extern Setting& carEngine;
        extern Setting& carSpeed;
        extern Setting& airSpeed;
        extern Setting& airTurning;
        extern Setting& airPush;
        extern Setting& carSeconds;
        extern Setting& carSteering;
        extern Setting& carGrip;
        extern Setting& carGears;
        extern Setting& carLock;
        extern Setting& carWheelSize;
        extern Setting& carWheelFar;
        extern Setting& carWheelLow;
        extern Setting& carSeat;
        extern Setting& carTurnView;
        extern Setting& carGauge;
        extern Setting& carInterior;
        extern Setting& carUnit;
        extern Setting& carBuzz;
        extern Setting& engineVolume;
        extern Setting& engineShare;
        extern Setting& engineStart;
        extern Setting& engineMuffler;
        extern Setting& engineExhaust;
        extern Setting& engineIntake;
        extern Setting& engineRattle;
        extern Setting& engineTurbo;
        extern Setting& enginePops;
        extern Setting& engineRough;
        extern Setting& enginePitch;
        extern Setting& engineIdle;
        extern Setting& engineRedline;
        extern Setting& engineTires;
        extern Setting& engineHorn;
        extern Setting& engineFileRpm;
        extern Setting& menuOnline;
        extern Setting& watchEvents;
        extern Setting& royalePlay;
        extern Setting& petKind;
        extern Setting& petRarity;
        extern Setting& petColour;
        extern Setting& petEyes;
        extern Setting& petSize;
        extern Setting& rainLightning;
        extern Setting& swapAuto;
        extern Setting& missileKind;
        extern Setting& missileCount;
        extern Setting& missileSpeed;
        extern Setting& missileRange;
        extern Setting& carBody;
        extern Setting& carOthers;
        extern Setting& carExit;
        extern Setting& carDrift;
        extern Setting& carAngle;
        extern Setting& engineFrom;
        extern Setting& carsVolume;
        extern Setting& eventMusic;
        extern Setting& eventScope;
        extern Setting& protectEvents;
        extern Setting& messageScope;
        extern Setting& joinable;
        extern Setting& botHurt;
        extern Setting& lastPage;
        extern Setting& lastCategory;
    }
}
