#include "Core.hpp"
#include "Data.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>

namespace BloodedVR {
    namespace {
        struct Store {
            std::vector<std::unique_ptr<Setting>> settings;
            std::vector<std::unique_ptr<Mod>> mods;
            std::vector<std::string> categories;
            std::vector<std::string> groups;
        };

        Store& Storage() {
            static Store store;
            return store;
        }

        void AddUnique(std::vector<std::string>& list, const std::string& value) {
            if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
        }

        Setting& Add(std::unique_ptr<Setting> setting) {
            Store& store = Storage();
            if (!setting->group.empty()) AddUnique(store.groups, setting->group);
            store.settings.push_back(std::move(setting));
            return *store.settings.back();
        }

        Setting& Toggle(const char* group, const char* key, const char* label, bool on) {
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Toggle, on ? 1.0f : 0.0f, 0.0f, 1.0f, 1.0f));
        }

        Setting& Integer(const char* group, const char* key, const char* label, int value, int low, int high, int step = 1) {
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Integer, value, low, high, step));
        }

        Setting& Decimal(const char* group, const char* key, const char* label, float value, float low, float high, float step) {
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Decimal, value, low, high, step));
        }

        Setting& Choice(const char* group, const char* key, const char* label, int value, std::vector<std::string> options) {
            const float last = static_cast<float>(options.size()) - 1.0f;
            return Add(std::make_unique<Setting>(key, label, group, SettingKind::Choice, value, 0.0f, last, 1.0f, std::move(options)));
        }

        std::vector<std::string> ThemeNames() {
            std::vector<std::string> names;
            for (const auto& theme : Data::themes) names.emplace_back(theme.name);
            return names;
        }

        std::vector<std::string> VfxNames() {
            std::vector<std::string> names;
            for (int id : Data::vfx) names.push_back("VFX " + std::to_string(id));
            return names;
        }

        std::vector<std::string> SfxNames() { return Data::sfx; }

        std::mutex taskLock;
        std::vector<std::function<void()>> tasks;
        std::atomic<bool> locked{false};
        std::atomic<bool> paused{false};
        std::atomic<bool> sparing{false};
        std::mutex toastLock;
        std::deque<Toast> toasts;
        std::mutex playerLock;
        std::vector<PlayerEntry> players;

        bool Guard(const std::string& name, const std::function<void()>& action) {
            if (!action) return true;
            try {
                action();
                return true;
            } catch (...) {
                Runtime::Notify("Mod error", name + " was stopped");
                return false;
            }
        }

        bool Stopped(const Mod& mod) {
            return paused.load() && !(sparing.load() && mod.spared);
        }

        void Resume() {
            paused = false;
            sparing = false;
            for (const auto& mod : Registry::Mods()) {
                if (mod->resting.exchange(false)) Runtime::SetEnabled(*mod, true, false);
            }
        }
    }

    Setting::Setting(std::string key, std::string label, std::string group, SettingKind kind,
                     float fallback, float minimum, float maximum, float step,
                     std::vector<std::string> options)
            : key(std::move(key)), label(std::move(label)), group(std::move(group)), kind(kind),
              minimum(minimum), maximum(maximum), step(step), fallback(fallback),
              options(std::move(options)), value(fallback) {}

    void Setting::Set(float next) {
        if (!std::isfinite(next)) return;
        next = std::clamp(next, minimum, maximum);
        if (kind != SettingKind::Decimal) next = std::round(next);
        if (value.exchange(next) != next) Config::MarkDirty();
    }

    void Setting::Step(int direction) {
        const double now = Runtime::Now();
        streak = kind == SettingKind::Integer && now - lastStep < 0.2 && direction == lastDirection ? streak + 1 : 0;
        lastStep = now;
        lastDirection = direction;
        const float fast = (maximum - minimum) / step > 100.0f ? (streak > 30 ? 10.0f : streak > 10 ? 5.0f : 1.0f) : 1.0f;
        const float current = value.load();
        float next = current + step * fast * static_cast<float>(direction);
        const float slack = step * 0.01f;
        if (next > maximum + slack) next = current < maximum - slack ? maximum : minimum;
        if (next < minimum - slack) next = current > minimum + slack ? minimum : maximum;
        Set(next);
    }

    std::string Setting::Text() const {
        if (kind == SettingKind::Toggle) return On() ? "On" : "Off";
        if (kind == SettingKind::Choice) return options[std::clamp(Int(), 0, static_cast<int>(options.size()) - 1)];
        if (kind == SettingKind::Integer) return std::to_string(Int());
        char text[32];
        std::snprintf(text, sizeof text, step < 0.01f ? "%.3f" : "%.2f", Float());
        return text;
    }

    namespace Options {
        Setting& theme = Choice("", "look", "Theme", 0, ThemeNames());

        Setting& customColours = Toggle("Color", "custom_colours", "Custom Colors", false);
        Setting& mainRed = Decimal("Color", "accent_r", "Accent Red", 0.42f, 0, 1, 0.05f);
        Setting& mainGreen = Decimal("Color", "accent_g", "Accent Green", 0.55f, 0, 1, 0.05f);
        Setting& mainBlue = Decimal("Color", "accent_b", "Accent Blue", 1.0f, 0, 1, 0.05f);
        Setting& secondRed = Decimal("Color", "back_r", "Background Red", 0.06f, 0, 1, 0.05f);
        Setting& secondGreen = Decimal("Color", "back_g", "Background Green", 0.07f, 0, 1, 0.05f);
        Setting& secondBlue = Decimal("Color", "back_b", "Background Blue", 0.12f, 0, 1, 0.05f);
        Setting& rainbow = Toggle("Color", "rainbow", "Rainbow Accent", false);
        Setting& rainbowSpeed = Decimal("Color", "rainbow_speed", "Rainbow Speed", 0.2f, 0.05f, 2, 0.05f);
        Setting& menuStyle = Choice("Menu", "menu_kind", "Menu Style", 0, {"Touch Board", "Laser Panel"});
        Setting& panelDesign = Choice("Menu", "panel_design", "Panel Design", 0, {"Classic", "Console"});
        Setting& placement = Choice("Menu", "placement", "Menu Placement", 0, {"On Hand", "In Front"});
        Setting& menuSize = Decimal("Menu", "menu_size", "Menu Size", 1, 0.5f, 3, 0.1f);
        Setting& pointerSize = Integer("Menu", "pointer_size", "Pointer Size", 5, 1, 20);
        Setting& pointerReach = Decimal("Menu", "pointer_reach", "Pointer Reach", 0.11f, 0, 0.25f, 0.01f);
        Setting& pointerHeight = Decimal("Menu", "pointer_height", "Pointer Height", 0, -0.12f, 0.12f, 0.01f);
        Setting& menuButton = Choice("Menu", "menu_button", "Menu Button", 0, {"Left Secondary (Y)", "Left Primary (X)", "Right Secondary (B)", "Right Primary (A)"});
        Setting& rightHanded = Toggle("Menu", "right_handed", "Menu On Right Hand", false);
        Setting& toggleMenu = Toggle("Menu", "toggle_menu", "Toggle Menu (Off = Hold)", true);
        Setting& holdRepeat = Toggle("Menu", "hold_repeat", "Hold Arrows To Repeat", true);
        Setting& rememberCategory = Toggle("Menu", "remember_category", "Reopen Last Page", true);
        Setting& handX = Decimal("Menu", "hand_x", "Move Menu X", 0, -0.3f, 0.3f, 0.01f);
        Setting& handY = Decimal("Menu", "hand_y", "Move Menu Y", 0, -0.3f, 0.3f, 0.01f);
        Setting& handZ = Decimal("Menu", "hand_z", "Move Menu Z", 0, -0.3f, 0.3f, 0.01f);
        Setting& handTilt = Integer("Menu", "hand_tilt", "Tilt Menu", 0, -180, 180, 5);
        Setting& handTurn = Integer("Menu", "hand_turn", "Turn Menu", 0, -180, 180, 5);
        Setting& handRoll = Integer("Menu", "hand_roll", "Roll Menu", 0, -180, 180, 5);

        Setting& animateButtons = Toggle("Animation", "animations", "Animations", true);
        Setting& openAnimation = Choice("Animation", "open_style", "Open Animation", 0, {"Grow", "Unfold", "Fade", "None"});
        Setting& transition = Choice("Animation", "page_style", "Page Animation", 0, {"Cascade", "Slide", "Fade", "None"});
        Setting& transitionSpeed = Choice("Animation", "animation_speed", "Animation Speed", 1, {"Slow", "Normal", "Fast"});
        Setting& haptics = Decimal("Animation", "haptics", "Touch Vibration", 0.3f, 0, 1, 0.1f);
        Setting& hoverGlow = Toggle("Animation", "hover_glow", "Hover Glow", true);
        Setting& hoverTicks = Toggle("Animation", "hover_ticks", "Hover Ticks", true);
        Setting& menuAmbience = Toggle("Animation", "menu_ambience", "Ambient Effects", true);

        Setting& menuSound = Choice("Sound", "open_sound", "Menu Sound", 0, {"Soft", "Chime", "Pop", "Glass", "Retro", "Breeze", "Silent"});
        Setting& pressSound = Choice("Sound", "touch_sound", "Touch Sound", 0, {"Tick", "Pop", "Click", "Bubble", "Blip", "Thud", "Key", "Drop", "Silent"});
        Setting& soundVolume = Decimal("Sound", "sound_volume", "Menu Volume", 0.5f, 0, 1, 0.05f);
        Setting& boardVolume = Decimal("Sound", "board_volume", "Sound Board Volume", 0.7f, 0.05f, 2, 0.05f);
        Setting& boardMic = Toggle("Sound", "board_mic", "Play Through Mic", true);
        Setting& boardHear = Toggle("Sound", "board_hear", "Hear Sounds Yourself", true);
        Setting& buttonSound = Choice("Sound", "button_sound", "Sound Button Sound", 143, SfxNames());

        Setting& notifications = Toggle("Notification", "notifications", "Show Notifications", true);
        Setting& notificationTime = Decimal("Notification", "notification_time", "Notification Time", 3, 1, 10, 0.5f);
        Setting& restoreMods = Toggle("Notification", "restore_mods", "Restore Enabled Mods", true);
        Setting& arrayList = Toggle("Notification", "array_list", "Enabled Mods Overlay", true);

        Setting& flySpeed = Integer("Movement", "fly_speed", "Fly Speed", 10, 1, 40);
        Setting& flyBob = Toggle("Movement", "fly_bob", "Fly Bob", false);
        Setting& speedMultiplier = Decimal("Movement", "speed_multiplier", "Speed Boost Multiplier", 1.2f, 1.05f, 2, 0.05f);
        Setting& gravityType = Choice("Movement", "gravity_type", "Gravity Modifier", 1, {"Zero", "Low", "High", "Reverse"});
        Setting& wallStrength = Integer("Movement", "wall_strength", "Wall Assist Strength", 5, 1, 20);
        Setting& pullStrength = Integer("Movement", "pull_strength", "Pull Strength", 3, 1, 10);
        Setting& armLength = Decimal("Yourself", "arm_length", "Arm Length", 1.25f, 1, 2.5f, 0.05f);
        Setting& playerSize = Decimal("Yourself", "player_size", "Player Size", 1, 0.3f, 3, 0.1f);
        Setting& timeScale = Decimal("Movement", "time_scale", "Time Scale", 0.5f, 0.2f, 2, 0.1f);
        Setting& dashStrength = Integer("Movement", "dash_strength", "Dash Strength", 8, 1, 30);
        Setting& walkSpeed = Integer("Movement", "walk_speed", "Walk Speed", 4, 1, 15);
        Setting& jumpStrength = Integer("Movement", "jump_strength", "Jump Strength", 6, 2, 20);
        Setting& airJumps = Integer("Movement", "air_jumps", "Extra Air Jumps", 1, 0, 5);
        Setting& glideSpeed = Integer("Movement", "glide_speed", "Glide Speed", 8, 3, 25);
        Setting& glideSpan = Decimal("Movement", "glide_span", "Glide Arm Width (m)", 1.0f, 0.6f, 1.6f, 0.1f);

        Setting& homeTarget = Choice("Teleport", "home_target", "Home Trip Goes To", 1, {"My Saved Home", "Selling Machine", "Stash", "Spawn"});
        Setting& rewindSpeed = Integer("Teleport", "rewind_speed", "Rewind Speed", 12, 4, 30, 2);

        Setting& platformShape = Choice("Platform", "platform_shape", "Platform Shape", 0, {"Cube", "Sphere", "Cylinder"});
        Setting& platformSize = Decimal("Platform", "platform_size", "Platform Size", 0.3f, 0.1f, 1, 0.05f);
        Setting& platformInvisible = Toggle("Platform", "platform_invisible", "Invisible Platforms", false);
        Setting& platformSticky = Toggle("Platform", "platform_sticky", "Sticky Platforms", false);

        Setting& gunHand = Choice("Gun", "gun_hand", "Gun Hand", 0, {"Right", "Left"});
        Setting& gunOrigin = Choice("Gun", "beam_from", "Beam Starts At", 0, {"Hand", "Eyes"});
        Setting& gunTilt = Integer("Gun", "aim_tilt", "Aim Tilt", 0, -60, 60, 5);
        Setting& gunStyle = Choice("Gun", "beam", "Beam", 0, {"Straight", "Spark", "Coil", "Ripple", "Bow"});
        Setting& gunWidth = Decimal("Gun", "gun_width", "Beam Width", 0.02f, 0.005f, 0.1f, 0.005f);
        Setting& gunPointer = Decimal("Gun", "gun_pointer", "Target Dot Size", 0.1f, 0.02f, 0.5f, 0.02f);
        Setting& gunColour = Choice("Gun", "beam_color", "Beam Color", 0, {"Menu Accent", "Hit Or Miss", "Rainbow", "White"});

        Setting& espWidth = Decimal("Visual", "esp_width", "ESP Line Width", 0.015f, 0.005f, 0.1f, 0.005f);
        Setting& espRainbow = Toggle("Visual", "esp_rainbow", "Rainbow ESP", false);
        Setting& espRange = Integer("Visual", "esp_range", "ESP Range", 200, 20, 500, 20);
        Setting& nightBrightness = Decimal("Visual", "night_brightness", "Night Vision Brightness", 0.8f, 0.2f, 2, 0.1f);
        Setting& lampBrightness = Integer("Visual", "lamp_brightness", "Head Lamp Brightness", 10, 1, 50, 3);
        Setting& viewDistance = Integer("Visual", "view_distance", "Performance View Distance (m)", 100, 30, 500, 10);
        Setting& lootNameRange = Integer("Visual", "loot_name_range", "Loot Names Range (m)", 15, 5, 60, 5);
        Setting& radarRange = Integer("Visual", "radar_range", "Radar Range (m)", 30, 10, 100, 5);

        Setting& lootRange = Integer("Item", "loot_range", "Nearby Loot Range (m)", 10, 3, 40);
        Setting& petKind = Choice("Pet", "pet_kind", "Pet", 0, {"Cutie", "Angry Cutie", "Gobbler", "Festive Gobbler", "Festive Green Gobbler", "Festive Red Cutie", "Festive Green Cutie", "Festive Red Gobbler"});
        Setting& petRarity = Choice("Pet", "pet_rarity", "Pet Rarity", 5, {"Common", "Uncommon", "Rare", "Epic", "Legendary", "Mythic"});
        Setting& petColour = Integer("Pet", "pet_color", "Pet Color", 1, 1, 8);
        Setting& petEyes = Choice("Pet", "pet_eyes", "Pet Eyes", 0, {"Normal", "Star", "Sparkle", "Heart", "Moon", "Double"});
        Setting& petSize = Decimal("Pet", "pet_size", "Pet Size", 1.0f, 0.5f, 4.0f, 0.25f);

        Setting& quickButton = Choice("Menu", "quick_button", "Quick Wheel Button", 0, {"Left Stick Click", "Right Stick Click", "Left X", "Right A"});

        Setting& item = Choice("Item", "item", "Item", 0, Data::itemOptions);
        Setting& prefab = Choice("Item", "prefab", "Prefab", 0, Data::prefabs);
        Setting& vfx = Choice("Item", "vfx", "Effect", 1, VfxNames());
        Setting& itemHue = Integer("Item", "item_hue", "Item Hue", 128, 0, 255, 1);
        Setting& itemSaturation = Integer("Item", "item_saturation", "Item Saturation %", 100, 0, 100, 1);
        Setting& itemBrightness = Integer("Item", "item_brightness", "Item Brightness %", 100, 0, 100, 1);
        Setting& itemSize = Integer("Item", "item_size", "Item Size % (0 = Normal)", 50, -100, 100, 10);
        Setting& randomSmallest = Integer("Item", "random_smallest", "Random Smallest Size %", -100, -100, 100, 10);
        Setting& randomLargest = Integer("Item", "random_largest", "Random Largest Size %", 100, -100, 100, 10);
        Setting& itemAmount = Integer("Item", "item_amount", "Items Per Batch", 5, 1, 250);
        Setting& launchSpeed = Integer("Item", "launch_speed", "Item Launch Speed", 25, 5, 60, 5);

        Setting& spawnSpeed = Integer("Spawning", "spawn_speed", "Spawns Per Second", 3, 1, 10);
        Setting& spawnAmount = Integer("Spawning", "spawn_amount", "Objects Per Spawn", 1, 1, 250);
        Setting& itemLimit = Integer("Spawning", "item_limit", "Most Objects At Once", 40, 10, 250, 10);
        Setting& projectileLimit = Integer("Spawning", "projectile_limit", "Most Projectiles At Once", 150, 50, 300, 50);
        Setting& projectileLife = Integer("Spawning", "projectile_life", "Projectile Lifetime (Seconds)", 5, 1, 30, 1);
        Setting& projectile = Choice("Spawning", "projectile", "Projectile", 0, {"Rocket", "Egg Rocket", "Shoe Rocket", "Spear Rocket", "Grenade", "Flare", "Rebar", "Explosive Egg", "Cluster Egg", "Random", "Snowball"});
        Setting& projectileSpeed = Integer("Spawning", "projectile_speed", "Projectile Speed", 30, 5, 100, 5);
        Setting& missileKind = Choice("Missiles", "missile_kind", "Missile", 0, {"Rocket", "Egg Rocket", "Shoe Rocket", "Spear Rocket"});
        Setting& missileCount = Integer("Missiles", "missile_count", "Missiles Per Shot", 4, 1, 8);
        Setting& missileSpeed = Integer("Missiles", "missile_speed", "Missile Speed", 25, 10, 50, 5);
        Setting& missileRange = Integer("Missiles", "missile_range", "Lock Range (m)", 60, 20, 100, 10);
        Setting& musicVolume = Integer("Music", "music_volume", "Music Volume %", 100, 10, 100, 10);
        Setting& musicScale = Choice("Music", "music_scale", "Notes You Can Play", 0, {"Easy", "Major", "Minor", "Blues", "Every Note", "Slide"});
        Setting& musicKey = Choice("Music", "music_key", "Music Key", 0, {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
        Setting& musicOctaves = Integer("Music", "music_octaves", "Octaves", 2, 1, 3);
        Setting& songInstrument = Choice("Music", "song_instrument", "Songs Play On", 2, {"Theremin", "Ukulele", "Both"});
        Setting& songTempo = Integer("Music", "song_tempo", "Song Speed %", 100, 50, 200, 10);
        Setting& songRepeat = Toggle("Music", "song_repeat", "Repeat Songs", false);
        Setting& rockReplace = Toggle("Rock Printer", "rock_replace", "Replace Whole Asteroid", true);
        Setting& rockFill = Integer("Rock Printer", "rock_fill", "Size On Asteroids %", 100, 30, 100, 10);
        Setting& rockSize = Integer("Rock Printer", "rock_size", "Size In Caves (blocks)", 14, 8, 45, 1);
        Setting& rockTurn = Choice("Rock Printer", "rock_turn", "Turn Shape", 0, {"To Me", "Right", "Away", "Left"});
        Setting& rockLetters = Integer("Rock Printer", "rock_letters", "Letter Thickness", 4, 2, 12);
        Setting& rockSpeed = Choice("Rock Printer", "rock_speed", "Print Speed", 1, {"Slow", "Normal", "Fast"});

        Setting& giveawayBags = Integer("Bag", "giveaway_bags", "Bags At Once", 1, 1, 250);
        Setting& giveawayItems = Integer("Bag", "giveaway_items", "Items In Each Bag", 30, 1, 30);
        Setting& giveawayKind = Choice("Bag", "giveaway_kind", "Giveaway Bags Hold", 0, {"Rare Items", "Random Items", "Picked Item"});
        Setting& moneyWorth = Choice("Bag", "money_worth", "Money Bag Worth", 4, {"10,000", "50,000", "100,000", "500,000", "1,000,000", "5,000,000"});
        Setting& stashDupeAmount = Choice("Bag", "stash_dupe_amount", "Stash Dupe Amount", 0, {"2x", "3x", "5x", "10x", "20x", "50x"});

        Setting& sellValue = Integer("Experimental", "sell_value", "Sell Value (Times)", 10, 2, 100);

        Setting& ghostButton = Choice("Yourself", "ghost_button", "Ghost Button", 1, {"None", "Right A", "Right B", "Left X"});
        Setting& fakeLag = Decimal("Yourself", "fake_lag", "Fake Lag (Seconds)", 0.6f, 0.1f, 3.0f, 0.1f);
        Setting& spinSpeed = Integer("Yourself", "spin_speed", "Spin Speed", 720, 90, 1800, 90);
        Setting& headTrick = Choice("Yourself", "head_trick", "Head Trick", 0, {"Spin", "Backwards", "Upside Down", "Shake"});

        Setting& blockKills = Choice("Yourself", "block_kills", "Block Kills", 2, {"From Players", "And In Safe Zones", "Everywhere"});
        Setting& voiceKind = Choice("Yourself", "voice_kind", "My Voice", 0, {"Squeaky", "Muffled"});
        Setting& allowPushes = Toggle("Yourself", "allow_pushes", "Heart Guns Can Push Me", false);

        Setting& wingItem = Choice("Wings", "wing_item", "Wing Item", 0, {"Glow Sticks", "Bones", "Planks", "Metal Rods", "Umbrellas", "Picked Item"});
        Setting& wingColour = Choice("Wings", "wing_color", "Wing Color", 1, {"Normal", "Rainbow", "Blue", "Pink", "Gold", "Red", "Item Settings"});
        Setting& wingFeathers = Integer("Wings", "wing_feathers", "Feathers Per Wing", 8, 4, 14);
        Setting& wingSpan = Decimal("Wings", "wing_span", "Wing Span", 1.3f, 0.5f, 2.5f, 0.1f);
        Setting& wingSize = Integer("Wings", "wing_size", "Feather Size %", 0, -100, 100, 10);
        Setting& wingFlap = Decimal("Wings", "wing_flap", "Flap Speed", 1, 0, 3, 0.25f);
        Setting& domainItem = Choice("Domain", "domain_item", "Domain Item", 0, {"Metal Ball", "Picked Item", "Random Items"});
        Setting& domainColour = Choice("Domain", "domain_colour", "Domain Color", 0, {"Purple", "Red", "Blue", "Rainbow", "Item Settings"});
        Setting& domainCount = Integer("Domain", "domain_count", "Domain Item Count", 60, 20, 100, 10);
        Setting& domainRadius = Integer("Domain", "domain_radius", "Domain Radius (m)", 5, 3, 10);
        Setting& domainSize = Integer("Domain", "domain_size", "Domain Item Size %", 100, -100, 100, 10);
        Setting& domainSpin = Integer("Domain", "domain_spin", "Domain Spin Speed (0 = Off)", 0, 0, 60, 5);
        Setting& domainBackdrop = Toggle("Domain", "domain_backdrop", "Dark Backdrop", true);
        Setting& builderItem = Choice("Builder", "builder_item", "Block", 0, {"Wood Pallet", "Crate", "Cardboard Box", "Plank", "Wood Log", "Wireframe Cube", "Cube Frame", "Picked Item"});
        Setting& builderColour = Choice("Builder", "builder_colour", "Block Color", 0, {"Normal", "Item Settings", "Rainbow"});
        Setting& builderSize = Integer("Builder", "builder_size", "Block Size % (0 = Normal)", 0, -100, 100, 10);
        Setting& builderGrid = Decimal("Builder", "builder_grid", "Grid Size (m, New Builds)", 0.5f, 0.2f, 2, 0.1f);
        Setting& builderLimit = Integer("Builder", "builder_limit", "Most Blocks", 60, 20, 100, 10);
        Setting& builderSlot = Integer("Builder", "builder_slot", "Save Slot (0 = Last Removed)", 1, 0, 5);
        Setting& builderRemove = Toggle("Builder", "builder_remove", "Remove Blocks When Turned Off", true);

        Setting& holeRadius = Integer("Black Hole", "hole_radius", "Pull Range (m)", 15, 5, 30, 5);
        Setting& holeCount = Integer("Black Hole", "hole_count", "Most Items", 25, 5, 40, 5);
        Setting& holeTime = Integer("Black Hole", "hole_time", "Pull Time (Seconds)", 5, 2, 10);
        Setting& holeBlast = Integer("Black Hole", "hole_blast", "Blast Speed", 15, 5, 30, 5);

        Setting& strikeAmmo = Choice("Air Strike", "strike_ammo", "Ammo", 0, {"Rocket", "Egg Rocket", "Shoe Rocket", "Spear Rocket", "Grenade", "Flare", "Rebar", "Explosive Egg", "Cluster Egg"});
        Setting& strikePattern = Choice("Air Strike", "strike_pattern", "Pattern", 0, {"Line", "Circle"});
        Setting& strikeCount = Integer("Air Strike", "strike_count", "Rockets", 8, 3, 15);
        Setting& strikeDelay = Integer("Air Strike", "strike_delay", "Countdown (Seconds)", 3, 1, 5);

        Setting& emoteButton = Choice("Emotes", "emote_button", "Emote Wheel Button", 0, {"Right B", "Right A", "Left X"});
        Setting& emoteHead = Toggle("Emotes", "emote_head", "Emotes Move Your Body", true);
        Setting& emoteTilt = Integer("Emotes", "emote_tilt", "Emote Hand Tilt", 0, -90, 90, 5);
        Setting& emoteSounds = Toggle("Emotes", "emote_sounds", "Emotes Play Your Sounds", true);
        Setting& emoteHover = Toggle("Emotes", "emote_hover", "Emotes Hover You", true);
        Setting& emoteHeight = Decimal("Emotes", "emote_height", "Emote Hover Height", 1.0f, 0.2f, 5.0f, 0.2f);

        Setting& showMenuUser = Toggle("Menu", "show_menu_user", "Show Others I Use This Menu", true);
        Setting& inventionStashable = Toggle("Inventions", "invention_stashable", "Spawn Inventions As Stashable", false);
        Setting& showMyCrown = Toggle("", "show_my_crown", "See My Crown", true);

        Setting& botVoice = Toggle("Blood Bot", "bot_voice", "Bot Answers Out Loud", true);
        Setting& botVoiceProvider = Choice("Blood Bot", "bot_voice_provider", "Bot Voice", 0, {"Original", "Fish Audio"});
        Setting& botHearMe = Toggle("Blood Bot", "bot_hear_me", "Bot Listens To You Too", true);
        Setting& botTeleport = Toggle("Blood Bot", "bot_teleport", "Bot Can Teleport You", true);
        Setting& botBeef = Toggle("Blood Bot", "bot_beef", "Bot Hates Blue Star", true);
        Setting& botMost = Integer("Blood Bot", "bot_most", "Most Items For Others", 5, 1, 250);
        Setting& botWait = Integer("Blood Bot", "bot_wait", "Seconds Between Requests", 3, 0, 30);

        Setting& layout = Choice("Laser Panel", "panel_layout", "Layout", 0, {"Tabs", "Sidebar"});
        Setting& buttonsPerPage = Integer("Laser Panel", "per_page", "Buttons Per Page", 8, 4, 10);
        Setting& docked = Toggle("Laser Panel", "docked", "Follow Hand", true);
        Setting& tooltips = Toggle("Laser Panel", "tooltips", "Tooltips", true);
        Setting& showFps = Toggle("Laser Panel", "show_fps", "Show FPS", true);
        Setting& opacity = Decimal("Laser Panel", "opacity", "Background Opacity", 0.94f, 0.2f, 1, 0.05f);
        Setting& rounding = Integer("Laser Panel", "rounding", "Corner Rounding", 16, 0, 40, 2);
        Setting& border = Integer("Laser Panel", "border", "Border Width", 3, 0, 10);
        Setting& fontScale = Decimal("Laser Panel", "font_scale", "Font Scale", 1, 0.7f, 1.5f, 0.05f);

        Setting& hoverHeight = Decimal("Movement", "hover_height", "Hover Height (m)", 2, 1, 20, 0.5f);
        Setting& hoverSpeed = Integer("Movement", "hover_speed", "Hover Speed", 5, 1, 20);
        Setting& cleanMicNoise = Choice("Yourself", "clean_mic_noise", "Clean Mic Filter", 1, {"Light", "Normal", "Strong"});
        Setting& cleanMicLevel = Toggle("Yourself", "clean_mic_level", "Clean Mic Evens Out My Volume", true);
        Setting& waterShape = Choice("Water Shapes", "water_shape", "Water Shape", 0, {"Wall", "Dome", "Fountain", "Ring"});
        Setting& waterTime = Integer("Water Shapes", "water_time", "Water Stays (Seconds)", 8, 3, 30);
        Setting& orbRange = Integer("Red And Blue", "orb_range", "Ball Range (m)", 10, 3, 20);
        Setting& orbCount = Integer("Red And Blue", "orb_count", "Most Items", 20, 5, 40, 5);
        Setting& orbBlast = Integer("Red And Blue", "orb_blast", "Red Blast Speed", 18, 5, 30);
        Setting& streamSpeed = Integer("Water Stream", "stream_speed", "Stream Speed", 14, 8, 30);
        Setting& streamPush = Integer("Water Stream", "stream_push", "Push Back (0 = Off)", 12, 0, 25);
        Setting& rainSize = Integer("Rain", "rain_size", "Rain Size (m)", 6, 3, 10);
        Setting& rainSky = Toggle("Rain", "rain_sky", "Storm Look (Only You)", true);
        Setting& rainLightning = Toggle("Rain", "rain_lightning", "Lightning Hits Monsters", true);
        Setting& floodHeight = Decimal("Flood", "flood_height", "Water Height (m)", 2.0f, 0.5f, 5.0f, 0.5f);
        Setting& floodRadius = Integer("Flood", "flood_radius", "Flood Size (m)", 12, 5, 20);
        Setting& floodCount = Integer("Flood", "flood_count", "Most Floating Items", 25, 5, 40, 5);
        Setting& floodSwim = Toggle("Flood", "flood_swim", "Swim In It", true);
        Setting& floodMist = Toggle("Flood", "flood_mist", "Blue Spray", true);
        Setting& ballSize = Decimal("Water Ball", "water_ball_size", "Ball Size (m)", 2.0f, 0.5f, 2.0f, 0.1f);
        Setting& ballSpeed = Integer("Water Ball", "water_ball_speed", "Throw Speed", 14, 6, 25);
        Setting& ballBlast = Integer("Water Ball", "water_ball_blast", "Item Blast Speed (0 = Off)", 15, 0, 30);
        Setting& jutsuRange = Integer("Jutsus", "jutsu_range", "Blast Size (m)", 6, 3, 15);
        Setting& jutsuPower = Integer("Jutsus", "jutsu_power", "Item Blast Speed (0 = Off)", 18, 0, 30);
        Setting& chidoriSpeed = Integer("Jutsus", "chidori_speed", "Chidori Dash Speed", 16, 8, 30);
        Setting& cloneCount = Integer("Jutsus", "clone_count", "Shadow Clones", 2, 1, 4);
        Setting& swapFar = Integer("Jutsus", "swap_far", "Substitution Distance (m)", 8, 3, 15);
        Setting& swapAuto = Toggle("Jutsus", "swap_auto", "Substitute Near Monsters", false);
        Setting& planetRocks = Integer("Jutsus", "planet_rocks", "Planet Rocks", 30, 12, 50);
        Setting& susanooColor = Choice("Jutsus", "susanoo_color", "Susanoo Color", 0, {"Purple", "Blue", "Green", "Red", "Gold"});
        Setting& saiyanForm = Choice("Dragon Ball", "saiyan_form", "Super Saiyan Form", 0, {"Super Saiyan", "God", "Blue", "Ultra Instinct", "Rose"});
        Setting& saiyanPower = Decimal("Dragon Ball", "saiyan_power", "Super Saiyan Speed", 1.6f, 1.0f, 3.0f, 0.1f);
        Setting& kiColor = Choice("Dragon Ball", "ki_color", "Ki Color", 0, {"Blue", "Gold", "Purple", "Red", "Green"});
        Setting& beamLong = Integer("Dragon Ball", "beam_long", "Beam Length (m)", 14, 6, 20);
        Setting& warpFar = Integer("Dragon Ball", "warp_far", "Teleport Distance (m)", 50, 10, 100, 5);
        Setting& kiRange = Integer("Dragon Ball", "ki_range", "Blast Size (m)", 6, 3, 15);
        Setting& kiPower = Integer("Dragon Ball", "ki_power", "Item Blast Speed (0 = Off)", 18, 0, 30);

        Setting& hurtDamage = Integer("Power", "hurt_damage", "Powers Damage To Players", 60, 1, 999, 5);
        Setting& hurtKill = Toggle("Power", "hurt_kill", "Powers One Shot Players", false);
        Setting& hurtRadius = Decimal("Power", "hurt_radius", "Player Hit Area %", 1.0f, 0.5f, 2.5f, 0.1f);
        Setting& launchForce = Decimal("Gun", "launch_force", "Launch Gun Force", 30.0f, 1.0f, 200.0f, 1.0f);
        Setting& launchRepeat = Decimal("Gun", "launch_repeat", "Launch Gun Repeat", 0.3f, 0.05f, 2.0f, 0.05f);
        Setting& carEngine = Choice("", "car_engine", "Engine", 2, {"4 Cylinder", "V6", "V8", "V10", "V12", "Rally Turbo", "Diesel Truck", "Motorbike", "Chopper", "Electric", "My Files", "Propeller Plane", "Fighter Jet", "Helicopter"});
        Setting& carSpeed = Integer("Car", "car_speed", "Top Speed (mph)", 50, 10, 150, 5);
        Setting& carSeconds = Integer("Car", "car_seconds", "Seconds To Top Speed", 5, 1, 15);
        Setting& carSteering = Decimal("Car", "car_steering", "Steering", 1, 0.5f, 2, 0.1f);
        Setting& carGrip = Decimal("Car", "car_grip", "Tire Grip", 1, 0.3f, 2, 0.1f);
        Setting& carGears = Integer("Car", "car_gears", "Gears (0 = Engine's Own)", 0, 0, 10);
        Setting& carLock = Integer("Car", "car_lock", "Wheel Turn (Degrees)", 150, 90, 450, 30);
        Setting& carWheelSize = Decimal("Car", "car_wheel_size", "Wheel Size", 1, 0.6f, 1.6f, 0.1f);
        Setting& carWheelFar = Integer("Car", "car_wheel_far", "Wheel Distance (cm)", 40, 20, 70, 5);
        Setting& carWheelLow = Integer("Car", "car_wheel_low", "Wheel Below Eyes (cm)", 32, 0, 70, 2);
        Setting& carSeat = Decimal("Car", "car_seat", "Seat Height (m)", 0.25f, 0, 1.5f, 0.05f);
        Setting& carTurnView = Toggle("Car", "car_turn_view", "Turn View With Car", true);
        Setting& carGauge = Toggle("Car", "car_gauge", "Show Gauge", true);
        Setting& carInterior = Toggle("Car", "car_interior", "Show Interior", true);
        Setting& carBody = Toggle("Car", "car_body", "Show Car Body", true);
        Setting& carOthers = Toggle("Car", "car_others", "Others See Your Car", true);
        Setting& carExit = Choice("Car", "car_exit", "Get Out Button", 0, {"Left Stick Click", "Right Stick Click", "Off"});
        Setting& carDrift = Toggle("Car", "car_drift", "Drift Mode", false);
        Setting& carAngle = Integer("Car", "car_angle", "Drift Angle (Degrees)", 40, 15, 60, 5);
        Setting& carUnit = Choice("Car", "car_unit", "Gauge Shows", 0, {"mph", "km/h"});
        Setting& carBuzz = Decimal("Car", "car_buzz", "Wheel Vibration", 0.5f, 0, 1, 0.1f);
        Setting& airSpeed = Integer("Aircraft", "air_speed", "Aircraft Speed (mph)", 60, 20, 150, 5);
        Setting& airTurning = Decimal("Aircraft", "air_turning", "Aircraft Turning", 1, 0.5f, 2, 0.1f);
        Setting& airPush = Toggle("Aircraft", "air_push", "Push The Wheel To Climb", false);
        Setting& engineVolume = Decimal("Engine Sound", "engine_volume", "Engine Volume", 1, 0, 2, 0.1f);
        Setting& engineShare = Choice("Engine Sound", "engine_share", "Others Hear It", 2, {"Off", "Quiet", "Normal", "Loud"});
        Setting& engineStart = Choice("Engine Sound", "engine_start", "Start Noise", 0, {"Full Start", "Quick Start", "Off"});
        Setting& engineMuffler = Choice("Engine Sound", "engine_muffler", "Muffler", 2, {"Straight Pipe", "Sport", "Stock", "Quiet"});
        Setting& engineExhaust = Decimal("Engine Sound", "engine_exhaust", "Exhaust", 1, 0, 2, 0.1f);
        Setting& engineIntake = Decimal("Engine Sound", "engine_intake", "Air Intake", 1, 0, 2, 0.1f);
        Setting& engineRattle = Decimal("Engine Sound", "engine_rattle", "Engine Rattle", 1, 0, 2, 0.1f);
        Setting& engineTurbo = Choice("Engine Sound", "engine_turbo", "Turbo", 0, {"Engine's Own", "Off", "Whistle", "Whistle + Flutter"});
        Setting& enginePops = Decimal("Engine Sound", "engine_pops", "Pops & Bangs", 1, 0, 3, 0.25f);
        Setting& engineRough = Decimal("Engine Sound", "engine_rough", "Rough Idle", 1, 0, 3, 0.25f);
        Setting& enginePitch = Decimal("Engine Sound", "engine_pitch", "Engine Pitch", 1, 0.5f, 2, 0.05f);
        Setting& engineIdle = Integer("Engine Sound", "engine_idle", "Idle RPM (0 = Own)", 0, 0, 3000, 50);
        Setting& engineRedline = Integer("Engine Sound", "engine_redline", "Redline RPM (0 = Own)", 0, 0, 16000, 250);
        Setting& engineTires = Decimal("Engine Sound", "engine_tires", "Tire Sounds", 1, 0, 2, 0.1f);
        Setting& engineHorn = Choice("Engine Sound", "engine_horn", "Horn", 0, {"Car", "Truck", "Ahooga", "Musical"});
        Setting& engineFileRpm = Integer("Engine Sound", "engine_file_rpm", "My Drive File Is At (RPM)", 3000, 500, 12000, 250);
        Setting& engineFrom = Choice("Engine Sound", "engine_from", "It Comes From", 0, {"The Car (Menu Users)", "Your Mic (Everyone)"});
        Setting& carsVolume = Decimal("Engine Sound", "cars_volume", "Other Cars' Volume", 1, 0, 2, 0.1f);
        Setting& eventMusic = Toggle("Menu", "event_music", "Event Music Plays Through My Mic", true);
        Setting& eventScope = Choice("", "event_scope", "Events Are For", 0, {"This Room", "Every Menu User"});
        Setting& protectEvents = Toggle("", "protect_events", "Protect My Events", true);
        Setting& messageScope = Choice("", "message_scope", "Messages Go To", 0, {"This Room", "Every Menu User", "One Menu User"});
        Setting& joinable = Toggle("Online", "joinable", "Joinable", true);
        Setting& botHurt = Toggle("Blood Bot", "bot_hurt", "Bot Can Kill Players For You", false);
        Setting& lastPage = Integer("", "last_page", "Last Page", 0, 0, 1000000);
        Setting& menuOnline = Toggle("Menu", "menu_online", "Connect To Menu Server", true);
        Setting& watchEvents = Toggle("Menu", "watch_events", "Watch The Owner's Events", true);
        Setting& royalePlay = Toggle("Online", "royale_play", "Play in my own Royale matches", true);

        Setting& lastCategory = Integer("", "last_category", "Last Page", -1, -1, 100);
    }

    namespace Registry {
        const std::vector<std::unique_ptr<Setting>>& Settings() { return Storage().settings; }
        const std::vector<std::unique_ptr<Mod>>& Mods() { return Storage().mods; }
        const std::vector<std::string>& Categories() { return Storage().categories; }
        const std::vector<std::string>& SettingGroups() { return Storage().groups; }

        Mod& AddToggle(std::string category, std::string name, std::string description,
                       std::function<void()> update, std::function<void()> onEnable,
                       std::function<void()> onDisable, std::vector<std::string> incompatible) {
            AddUnique(Storage().categories, category);
            auto mod = std::make_unique<Mod>();
            mod->name = std::move(name);
            mod->description = std::move(description);
            mod->category = std::move(category);
            mod->update = std::move(update);
            mod->onEnable = std::move(onEnable);
            mod->onDisable = std::move(onDisable);
            mod->incompatible = std::move(incompatible);
            Storage().mods.push_back(std::move(mod));
            return *Storage().mods.back();
        }

        Mod& AddButton(std::string category, std::string name, std::string description, std::function<void()> action) {
            Mod& mod = AddToggle(std::move(category), std::move(name), std::move(description), std::move(action));
            mod.type = ModType::Fixed;
            return mod;
        }

        Setting& AddSetting(std::unique_ptr<Setting> setting) { return Add(std::move(setting)); }
    }

    namespace Runtime {
        double Now() {
            using Clock = std::chrono::steady_clock;
            static const Clock::time_point start = Clock::now();
            return std::chrono::duration<double>(Clock::now() - start).count();
        }

        void Post(std::function<void()> task) {
            std::scoped_lock guard(taskLock);
            tasks.push_back(std::move(task));
        }

        void Notify(const std::string& title, const std::string& message) {
            if (!Options::notifications.On()) return;
            std::scoped_lock guard(toastLock);
            toasts.push_back({title, message, Now()});
            while (toasts.size() > 5) toasts.pop_front();
        }

        std::vector<Toast> Toasts() {
            std::scoped_lock guard(toastLock);
            const double oldest = Now() - Options::notificationTime.Float();
            while (!toasts.empty() && toasts.front().created < oldest) toasts.pop_front();
            return {toasts.begin(), toasts.end()};
        }

        void SetPlayers(std::vector<PlayerEntry> next) {
            std::scoped_lock guard(playerLock);
            players = std::move(next);
        }

        std::vector<PlayerEntry> Players() {
            std::scoped_lock guard(playerLock);
            return players;
        }

        void SetEnabled(Mod& mod, bool enabled, bool notify) {
            if (mod.type != ModType::Togglable) return;
            if (Stopped(mod)) {
                mod.resting = enabled;
                Config::MarkDirty();
                return;
            }
            if (mod.enabled.load() == enabled) return;
            if (enabled) {
                if (locked.load() || !mod.available.load()) return;
                for (const auto& other : Registry::Mods()) {
                    if (other.get() == &mod || !other->enabled.load()) continue;
                    const auto lists = [](const Mod& owner, const std::string& name) {
                        return std::find(owner.incompatible.begin(), owner.incompatible.end(), name) != owner.incompatible.end();
                    };
                    if (lists(mod, other->name) || lists(*other, mod.name)) SetEnabled(*other, false, notify);
                }
                if (!Guard(mod.name, mod.onEnable)) return;
                mod.enabled = true;
            } else {
                mod.enabled = false;
                Guard(mod.name, mod.onDisable);
            }
            Config::MarkDirty();
            if (notify) Notify(enabled ? "Enabled" : "Disabled", mod.name);
        }

        void Press(Mod& mod) {
            Post([&mod] {
                if (locked.load()) return;
                if (Stopped(mod) && !mod.always) {
                    Notify(mod.name, "Paused until the event is over");
                    return;
                }
                if (!mod.available.load()) {
                    Notify("Not in this game version", mod.name);
                    return;
                }
                if (mod.type == ModType::Togglable) {
                    SetEnabled(mod, !mod.enabled.load(), true);
                } else if (Guard(mod.name, mod.update)) {
                    Notify("Pressed", mod.name);
                }
            });
        }

        void DisableAll() {
            Post([] {
                for (const auto& mod : Registry::Mods()) SetEnabled(*mod, false, false);
                Notify("Disabled", "All mods");
            });
        }

        void CheckSupport() {
            for (const auto& mod : Registry::Mods()) {
                if (mod->supported) mod->available = Guard(mod->name, [&mod] { mod->available = mod->supported(); }) && mod->available.load();
            }
        }

        bool Locked() { return locked.load(); }

        void SetLocked(bool next) {
            if (next) for (const auto& mod : Registry::Mods()) SetEnabled(*mod, false, false);
            locked = next;
        }

        bool Paused() { return paused.load(); }

        void SetPaused(bool next) {
            SetPaused(next, false);
        }

        void SetPaused(bool next, bool spare) {
            if (paused.load() == next && (!next || sparing.load() == spare)) return;
            if (paused.load()) Resume();
            if (!next) return;
            sparing = spare;
            for (const auto& mod : Registry::Mods()) {
                if (spare && mod->spared) continue;
                const bool wasEnabled = mod->enabled.load();
                SetEnabled(*mod, false, false);
                mod->resting = wasEnabled;
            }
            paused = true;
        }

        void Tick() {
            std::vector<std::function<void()>> pending;
            {
                std::scoped_lock guard(taskLock);
                pending.swap(tasks);
            }
            for (const auto& task : pending) Guard("Menu action", task);
            for (const auto& mod : Registry::Mods()) {
                if (!mod->enabled.load()) continue;
                if (!Guard(mod->name, mod->update)) SetEnabled(*mod, false, false);
            }
            Config::Tick();
        }
    }
}
