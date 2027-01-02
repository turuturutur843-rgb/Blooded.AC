#include "HandMenu.hpp"
#include "Canvas.hpp"
#include "Coach.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include "Pages.hpp"
#include "Palette.hpp"
#include "Scene.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::HandMenu {
    namespace {
        using Canvas::Align;
        using Canvas::Colour;
        using Canvas::Painter;
        using Canvas::Rect;
        using Canvas::Way;
        using Pages::Row;
        using Scene::Holder;
        using Scene::Pose;
        using Scene::Quaternion;
        using Scene::Surface;
        using Scene::Vector3;

        constexpr const char* kVersion = "v3.0.0";
        const std::string kSearch = "Search";
        const std::string kEnabled = "Enabled Mods";

        constexpr float kUnit = 0.001f;
        constexpr float kWidth = 392.0f;
        constexpr float kHeight = 248.0f;
        constexpr float kKeysHeight = 176.0f;
        constexpr float kKeysGap = 8.0f;
        constexpr float kGripOverlap = 0.008f;
        constexpr float kTowardsFace = 0.03f;
        constexpr float kEdge = 10.0f;
        constexpr float kCorner = 16.0f;
        constexpr float kStripY = 47.0f;
        constexpr float kTabSize = 19.0f;
        constexpr float kTabBig = 29.0f;
        constexpr float kTabGap = 2.8f;
        constexpr float kArrow = 14.0f;
        constexpr int kTabCap = 16;
        constexpr float kTitleY = 74.0f;
        constexpr float kGridY = 106.0f;
        constexpr int kColumns = 3;
        constexpr int kLines = 3;
        constexpr int kPerPage = kColumns * kLines;
        constexpr float kCardGap = 6.0f;
        constexpr float kCardWidth = (kWidth - kEdge * 2.0f - kCardGap * (kColumns - 1)) / kColumns;
        constexpr float kCardHeight = 35.0f;
        constexpr float kCardPitch = 40.0f;
        constexpr float kFooterY = kGridY + kLines * kCardPitch - 2.0f;
        constexpr float kFooterHeight = 17.0f;
        constexpr int kDots = 8;
        constexpr float kKeyGap = 3.0f;
        constexpr float kKeyWidth = (kWidth - kEdge * 2.0f - kKeyGap * 9.0f) / 10.0f;
        constexpr float kKeyHeight = 22.0f;
        constexpr float kKeysTop = 42.0f;
        constexpr float kTouch = 2.0f;
        constexpr float kRelease = 9.0f;
        constexpr float kBehind = 45.0f;
        constexpr float kHover = 55.0f;
        constexpr float kPi = 3.14159265f;
        constexpr std::size_t kLongestText = 30;

        enum Id {
            kBack = 1,
            kFind,
            kLeave,
            kPageLast,
            kPageNext,
            kTabsLast,
            kTabsNext,
            kShift,
            kSpace,
            kErase,
            kCancel,
            kDone,
            kTab = 100,
            kRow = 200,
            kLess = 300,
            kMore = 400,
            kKey = 500,
            kStar = 600,
            kDot = 700,
            kColorWheel = 800,
            kColorHeld = 801,
            kColorAll = 802,
            kColorHex = 803,
            kColorRgb = 804,
            kColorHsl = 805,
            kCoachChoice = 9000,
        };

        enum class Phase { Closed, Opening, Open, Closing };
        enum class Typing { None, Search, Name };
        enum class Caps { Off, Once, Locked };

        struct Widget {
            int id = 0;
            int board = 0;
            Rect area;
            std::function<void()> press;
            std::function<void(float, float)> drag;
            bool repeat = false;
            Mod* favourite = nullptr;
            std::string hint;
        };

        struct Finger {
            bool armed = false;
            bool known = false;
            float x = 0.0f;
            float y = 0.0f;
            float depth = 0.0f;
            int held = -1;
            double nextHold = 0.0;
        };

        std::unique_ptr<Holder> anchor;
        std::unique_ptr<Holder> pointers[2];
        std::unique_ptr<Surface> boards[3];
        Canvas::Mesh meshes[3];
        std::vector<Widget> widgets;
        Palette::Look look;
        Finger fingers[2];
        std::map<int, double> pressedAt;
        std::map<int, float> pressX;
        std::map<std::string, std::pair<bool, double>> switches;
        std::map<int, float> hover;
        std::map<int, float> hoverWant;
        std::map<int, std::pair<bool, double>> chosenAt;
        std::map<std::string, std::pair<std::string, double>> bumps;
        int hovered[2] = {-1, -1};
        double hoverTickAt[2] = {-10.0, -10.0};

        enum class Glyph { Mark, Power, Star, Gear };
        struct Tab {
            std::string name;
            Glyph glyph = Glyph::Mark;
            Canvas::Mark mark = Canvas::Mark::Dots;
        };
        std::vector<Tab> strip;
        std::map<std::string, float> tabGrow;
        std::map<std::string, float> tabCentre;
        std::map<std::string, float> spin;
        std::string activeTab;
        double popAt = -10.0;
        double washAt = -10.0;
        Colour tint{1.0f, 0.12f, 0.22f, 1.0f};
        bool tintPlaced = false;
        float backShown = 0.0f;
        float runningShown = 0.0f;

        bool attachedLeft = true;
        bool floating = false;
        bool banOverlay = false;
        bool gliding = false;

        Phase phase = Phase::Closed;
        bool wanted = false;
        bool buttonBefore = false;
        bool gripHeld = false;
        double phaseStart = 0.0;
        double transitionStart = -10.0;
        int transitionWay = 1;
        double nextRefresh = 0.0;
        double lastPress = -10.0;
        double lastTick = 0.0;
        double now = 0.0;
        float shown = 0.0f;
        float frameDelta = 0.016f;
        double titleStart = -10.0;
        int titleWay = 1;
        double openedAt = -10.0;
        double keysStart = -10.0;

        std::string category;
        int page = 0;
        int tabPage = 0;
        std::vector<std::string> history;
        std::map<std::string, int> pageMemory;
        std::string query;
        std::vector<Row> rows;
        std::vector<std::string> tabs;

        std::string hint;
        std::optional<Card> coachCard;
        double hintUntil = 0.0;
        double leaveUntil = 0.0;

        Typing typing = Typing::None;
        std::string typed;
        Pages::Ask asking;
        Caps caps = Caps::Off;

        float Smooth(float t) {
            t = std::clamp(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        float Mix(float a, float b, float t) { return a + (b - a) * t; }

        bool Animated() { return Options::animateButtons.On(); }

        float Pace() {
            constexpr float paces[] = {1.7f, 1.0f, 0.55f};
            return paces[std::clamp(Options::transitionSpeed.Int(), 0, 2)];
        }

        float OutCubic(float t) {
            t = std::clamp(t, 0.0f, 1.0f);
            const float u = 1.0f - t;
            return 1.0f - u * u * u;
        }

        float OutBack(float t, float overshoot = 1.70158f) {
            t = std::clamp(t, 0.0f, 1.0f);
            const float u = t - 1.0f;
            return 1.0f + (overshoot + 1.0f) * u * u * u + overshoot * u * u;
        }

        float Approach(float current, float target, float rate) { return current + (target - current) * (1.0f - std::exp(-rate * frameDelta)); }

        bool Ambient() { return Animated() && Options::menuAmbience.On(); }

        float Cycle(double hertz, double offset = 0.0) { return static_cast<float>(std::fmod(now * hertz + offset, 1.0)); }

        float Wave(double hertz, double offset = 0.0) { return std::sin(Cycle(hertz, offset) * 2.0f * kPi); }

        float Hover(int id) {
            if (!Animated() || !Options::hoverGlow.On()) return 0.0f;
            const auto found = hover.find(id);
            return found == hover.end() ? 0.0f : found->second;
        }

        float Seed(int index, int salt) {
            const float value = std::sin(static_cast<float>(index) * 12.9898f + static_cast<float>(salt) * 78.233f) * 43758.5453f;
            return value - std::floor(value);
        }

        Colour Top(const Colour& colour) { return Canvas::Mix(colour, {1.0f, 1.0f, 1.0f, colour[3]}, Canvas::Brightness(colour) > 0.5f ? 0.38f : 0.07f); }

        Colour Bottom(const Colour& colour) { return Canvas::Mix(colour, {0.0f, 0.0f, 0.0f, colour[3]}, Canvas::Brightness(colour) > 0.5f ? 0.04f : 0.12f); }

        void Gloss(Painter& paint, const Rect& area, float radius, const Colour& fill) { paint.Gradient(area, radius, Top(fill), Bottom(fill)); }

        void GlossAccent(Painter& paint, const Rect& area, float radius, const Colour& accent) {
            paint.Gradient(area, radius, Canvas::Mix(accent, {1.0f, 1.0f, 1.0f, accent[3]}, 0.18f), Canvas::Mix(accent, {0.0f, 0.0f, 0.0f, accent[3]}, 0.12f));
        }

        void StepHover() {
            for (auto it = hover.begin(); it != hover.end();) {
                const auto want = hoverWant.find(it->first);
                const float target = want == hoverWant.end() ? 0.0f : want->second;
                it->second = Approach(it->second, target, target > it->second ? 20.0f : 8.0f);
                if (target <= 0.0f && it->second < 0.004f) it = hover.erase(it);
                else ++it;
            }
            for (const auto& want : hoverWant) hover.try_emplace(want.first, 0.0f);
            hoverWant.clear();
        }

        std::string Version() {
            if (Online::Outdated()) return "Update!";
            const int room = Online::RoomCount();
            if (room > 0) return std::to_string(room) + (room == 1 ? " player in code" : " players in code");
            const int online = Online::Count();
            return online > 0 ? std::to_string(online) + " online" : kVersion;
        }

        bool Special(const std::string& name) { return name == Pages::kSettings || name == kEnabled || name == Pages::kFavourites; }

        std::vector<std::string> TabNames() {
            std::vector<std::string> names;
            for (const std::string& name : Pages::Categories()) {
                if (!Special(name)) names.push_back(name);
            }
            return names;
        }

        std::string Home() {
            const std::vector<std::string> names = TabNames();
            return names.empty() ? Pages::kSettings : names.front();
        }

        std::vector<Row> CurrentRows() { return category == kSearch ? Pages::Search(query) : Pages::Rows(category); }

        int PageCount(std::size_t count, std::size_t perPage) { return std::max(1, static_cast<int>((count + perPage - 1) / perPage)); }

        int TabsPerPage() { return static_cast<int>(strip.size()) > kTabCap ? kTabCap - 3 : static_cast<int>(strip.size()); }

        void Say(const std::string& text, double seconds = 6.0) {
            hint = text;
            hintUntil = now + seconds;
        }

        void BuildStrip() {
            strip.clear();
            strip.push_back({kEnabled, Glyph::Power, Canvas::Mark::Dots});
            const std::vector<std::string> listed = Pages::Categories();
            if (std::find(listed.begin(), listed.end(), Pages::kFavourites) != listed.end()) strip.push_back({Pages::kFavourites, Glyph::Star, Canvas::Mark::Dots});
            for (const std::string& name : tabs) strip.push_back({name, Glyph::Mark, Canvas::MarkFor(name)});
            strip.push_back({Pages::kSettings, Glyph::Gear, Canvas::Mark::Dots});
        }

        void Refresh() {
            nextRefresh = now + 0.2;
            tabs = TabNames();
            BuildStrip();
            rows = CurrentRows();
            if (category == Pages::kFavourites && rows.empty()) {
                category = Home();
                history = {category};
                page = 0;
                Pages::Remember(category);
                rows = CurrentRows();
            }
            page = std::clamp(page, 0, PageCount(rows.size(), kPerPage) - 1);
            tabPage = std::clamp(tabPage, 0, PageCount(strip.size(), static_cast<std::size_t>(std::max(TabsPerPage(), 1))) - 1);
        }

        void StartTransition(int way) {
            transitionStart = now;
            transitionWay = way;
        }

        void SetCategory(std::string next, bool remember = true) {
            if (next == Pages::kMain) next = Home();
            pageMemory[category] = page;
            if (!category.empty() && Pages::Top(next) != Pages::Top(category)) washAt = now;
            if (remember) history.push_back(next);
            const bool back = !remember;
            category = next;
            const auto saved = pageMemory.find(next);
            page = Options::rememberCategory.On() && saved != pageMemory.end() ? saved->second : 0;
            if (next != kSearch) query.clear();
            switches.clear();
            Pages::Remember(next);
            Refresh();
            StartTransition(back ? -1 : 1);
            titleStart = now;
            titleWay = back ? -1 : 1;
            const std::string top = Pages::Top(category);
            const auto tab = std::find_if(strip.begin(), strip.end(), [&](const Tab& entry) { return entry.name == top; });
            if (tab != strip.end()) tabPage = static_cast<int>(tab - strip.begin()) / std::max(TabsPerPage(), 1);
        }

        void OpenTop(const std::string& name) {
            history.clear();
            SetCategory(name);
        }

        bool CanReturn() { return history.size() >= 2 || category == kSearch || Pages::Parent(category) != Pages::kMain; }

        void Return() {
            if (history.size() >= 2) {
                history.pop_back();
                SetCategory(history.back(), false);
                return;
            }
            const std::string parent = category == kSearch ? Home() : Pages::Parent(category);
            if (parent == Pages::kMain) return;
            SetCategory(parent, false);
            history = {parent};
        }

        void TurnPage(int step) {
            const int count = PageCount(rows.size(), kPerPage);
            if (count < 2) return;
            page = (page + step + count) % count;
            switches.clear();
            StartTransition(step);
        }

        void TurnTabs(int step) {
            const int count = PageCount(strip.size(), static_cast<std::size_t>(std::max(TabsPerPage(), 1)));
            tabPage = (tabPage + step + count) % count;
        }

        void OpenKeyboard(Typing purpose);

        void Choose(const Row& row) {
            if (!row.target.empty()) SetCategory(row.target);
            else if (row.ask) {
                asking = *row.ask;
                OpenKeyboard(Typing::Name);
            } else if (row.click) row.click();
        }

        std::string Clean(const Row& row) {
            std::string label = row.label;
            if (!row.target.empty() && label.size() > 2 && label.compare(label.size() - 2, 2, " >") == 0) label.resize(label.size() - 2);
            return label;
        }

        std::string Path() {
            if (category == kSearch) return Config::MenuName();
            std::string path;
            for (std::string at = Pages::Parent(category); at != Pages::kMain; at = Pages::Parent(at)) path = Pages::Label(at) + (path.empty() ? "" : " / " + path);
            return path.empty() ? Config::MenuName() : Config::MenuName() + " / " + path;
        }

        float Pressed(int id) {
            if (!Animated()) return 0.0f;
            const auto found = pressedAt.find(id);
            if (found == pressedAt.end()) return 0.0f;
            const float t = static_cast<float>(now - found->second);
            if (t < 0.0f || t > 0.45f) return 0.0f;
            return std::exp(-7.0f * t) * std::cos(11.5f * t);
        }

        struct Squeeze {
            Painter& paint;
            float amount;
            float zoom;
            float zoomX;
            float zoomY;

            Squeeze(Painter& paint, int id, const Rect& area) : paint(paint), zoom(paint.zoom), zoomX(paint.zoomX), zoomY(paint.zoomY) {
                const float press = Pressed(id);
                const float lift = Hover(id);
                amount = std::max(std::max(press, 0.0f), lift * 0.38f);
                paint.zoom = zoom * (1.0f - 0.08f * press + 0.032f * lift);
                paint.zoomX = area.MidX();
                paint.zoomY = area.MidY();
            }

            ~Squeeze() {
                paint.zoom = zoom;
                paint.zoomX = zoomX;
                paint.zoomY = zoomY;
            }
        };

        struct Entrance {
            Painter& paint;
            float alpha;
            float shiftX;
            float shiftY;

            Entrance(Painter& paint, float seen, float slideX, float slideY) : paint(paint), alpha(paint.alpha), shiftX(paint.shiftX), shiftY(paint.shiftY) {
                paint.alpha = alpha * seen;
                paint.shiftX = shiftX + slideX;
                paint.shiftY = shiftY + slideY;
            }

            ~Entrance() {
                paint.alpha = alpha;
                paint.shiftX = shiftX;
                paint.shiftY = shiftY;
            }
        };

        float Arrival(int order, float pace, float length) {
            if (!Animated() || Options::openAnimation.Int() == 3) return 1.0f;
            return std::clamp((static_cast<float>(now - openedAt) - 0.03f * pace * static_cast<float>(order)) / (length * pace), 0.0f, 1.0f);
        }

        float Chosen(int id, bool on) {
            auto found = chosenAt.find(id);
            if (found == chosenAt.end()) found = chosenAt.emplace(id, std::pair{on, -10.0}).first;
            if (found->second.first != on) found->second = {on, now};
            const float t = Animated() ? OutCubic(static_cast<float>(now - found->second.second) / 0.2f) : 1.0f;
            return on ? t : 1.0f - t;
        }

        void Ripple(Painter& paint, int id, const Rect& area) {
            if (!Animated()) return;
            const auto at = pressedAt.find(id);
            if (at == pressedAt.end()) return;
            const float t = static_cast<float>(now - at->second) / 0.45f;
            if (t < 0.0f || t >= 1.0f) return;
            const auto origin = pressX.find(id);
            const float centre = std::clamp(origin == pressX.end() ? area.MidX() : origin->second, area.x, area.Right());
            const float reach = OutCubic(t) * (area.w * 0.8f + 8.0f);
            const float left = std::max(area.x + 1.5f, centre - reach);
            const float right = std::min(area.Right() - 1.5f, centre + reach);
            if (right - left < 2.0f) return;
            const float fade = (1.0f - t) * (1.0f - t) * 0.3f;
            const Colour wave = Canvas::Mix(look.accent, {1.0f, 1.0f, 1.0f, 1.0f}, 0.4f);
            paint.Box({left, area.y + 1.2f, right - left, area.h - 2.4f}, std::min(5.0f, (right - left) * 0.5f), Canvas::Fade(wave, fade));
        }

        void Listen(int board, int id, const Rect& area, std::function<void()> press, std::string tip = {}, bool repeat = false, Mod* favourite = nullptr) {
            Widget widget;
            widget.id = id;
            widget.board = board;
            widget.area = area;
            widget.press = std::move(press);
            widget.repeat = repeat;
            widget.favourite = favourite;
            widget.hint = std::move(tip);
            widgets.push_back(std::move(widget));
        }

        void ListenDrag(int board, int id, const Rect& area, std::function<void(float, float)> drag, std::string tip = {}) {
            Widget widget;
            widget.id = id;
            widget.board = board;
            widget.area = area;
            widget.drag = std::move(drag);
            widget.hint = std::move(tip);
            widgets.push_back(std::move(widget));
        }

        Colour Lit(const Colour& fill, float amount) { return Canvas::Mix(fill, look.accent, amount * 0.55f); }

        constexpr Colour kWhite{1.0f, 1.0f, 1.0f, 1.0f};
        constexpr Colour kBlack{0.0f, 0.0f, 0.0f, 1.0f};

        Colour Hsv(float hue, float saturation, float value, float alpha) {
            hue -= std::floor(hue);
            const float k = hue * 6.0f;
            const auto channel = [&](float offset) {
                const float f = std::fmod(k + offset, 6.0f);
                return value * (1.0f - saturation * std::clamp(std::min(f, 4.0f - f), 0.0f, 1.0f));
            };
            return {channel(5.0f), channel(3.0f), channel(1.0f), alpha};
        }

        Colour Shifted(const Colour& colour, float hueShift, float saturation, float value) {
            const float high = std::max({colour[0], colour[1], colour[2]});
            const float low = std::min({colour[0], colour[1], colour[2]});
            const float span = high - low;
            float hue = 0.0f;
            if (span > 0.0001f) {
                if (high == colour[0]) hue = std::fmod((colour[1] - colour[2]) / span + 6.0f, 6.0f);
                else if (high == colour[1]) hue = (colour[2] - colour[0]) / span + 2.0f;
                else hue = (colour[0] - colour[1]) / span + 4.0f;
                hue /= 6.0f;
            }
            const float sat = high <= 0.0001f ? 0.0f : span / high;
            return Hsv(hue + hueShift, std::clamp(sat * saturation, 0.0f, 1.0f), std::clamp(high * value, 0.0f, 1.0f), 1.0f);
        }

        Colour TintFor(int index) {
            constexpr float shifts[] = {0.0f, -0.018f, 0.012f, -0.034f, 0.02f, -0.05f, 0.03f, -0.024f, 0.008f, -0.042f, 0.024f, -0.012f, -0.058f, 0.016f, -0.03f, 0.004f};
            const float shift = shifts[static_cast<std::size_t>(std::max(index, 0)) % 16];
            return Shifted(look.accent, shift, 1.0f, 0.95f);
        }

        std::string Lower(std::string text) {
            for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        }

        unsigned Hash(const std::string& text) {
            unsigned value = 2166136261u;
            for (const char c : text) value = (value ^ static_cast<unsigned char>(c)) * 16777619u;
            return value;
        }

        std::string Subtitle(const std::string& name) {
            static const std::map<std::string, std::string> known = {
                    {kEnabled, "Everything that is running"},
                    {Pages::kFavourites, "Mods you starred"},
                    {Pages::kSettings, "Make the menu yours"},
                    {kSearch, "Every mod and setting"},
                    {"Movement", "Fly, run, jump and climb"},
                    {"Teleport", "Waypoints and players"},
                    {"Yourself", "Your body, rig and looks"},
                    {"Visual", "ESP, lighting and view range"},
                    {"Items", "Spawn, edit and loot items"},
                    {"Monsters", "Spawn and control monsters"},
                    {"Weapons", "Guns, powers and effects"},
                    {"Fun", "Emotes, sounds and wings"},
                    {"Room", "Your room and who is in it"},
                    {"Online", "Other menu users and shared builds"},
                    {"Plugins", "Add-ons from other people"},
                    {"Experimental", "Unfinished, may break things"},
            };
            const auto found = known.find(name);
            if (found != known.end()) return found->second;
            if (name == Category::kBloodBot) return "Your voice-controlled bot";
            const std::string parent = Pages::Parent(name);
            return parent == Pages::kMain ? "" : "In " + Pages::Label(parent);
        }

        void Sweep(Painter& paint, const Rect& area, float t, float power) {
            if (t < 0.0f || t >= 1.0f || power <= 0.0f) return;
            const float centre = area.x - 8.0f + (area.w + 16.0f) * OutCubic(t);
            constexpr int kSlices = 7;
            constexpr float kSlice = 3.2f;
            for (int i = 0; i < kSlices; ++i) {
                const float u = (static_cast<float>(i) - (kSlices - 1) * 0.5f) / (kSlices * 0.5f);
                const float x = centre + (static_cast<float>(i) - (kSlices - 1) * 0.5f) * kSlice;
                const float edge = std::clamp(std::min(x - area.x, area.Right() - x) / 8.0f, 0.0f, 1.0f);
                const float strength = (1.0f - std::abs(u)) * edge * power * (1.0f - t * 0.6f);
                if (strength <= 0.004f) continue;
                paint.Box({x - kSlice * 0.5f, area.y + 1.4f, kSlice, area.h - 2.8f}, 0.0f, Canvas::Fade(kWhite, strength));
            }
        }

        void Rim(Painter& paint, const Rect& area, float radius, const Colour& colour) {
            paint.Frame(area, radius, 0.9f, colour);
        }

        Rect TabSlot(float x, float centre, float size) { return {x, centre - size * 0.5f, size, size}; }

        void PaintLogo(Painter& paint, float x, float y) {
            const float pulse = Ambient() ? 0.5f + 0.5f * Wave(0.45) : 0.5f;
            paint.RadialGlow(x, y + 1.0f, 15.0f, Canvas::Fade(look.accent, 0.28f + 0.16f * pulse), 14);
            paint.Drop(x, y, 17.0f, Canvas::Mix(look.accent, kWhite, 0.06f));
            paint.Drop(x - 1.5f, y + 1.4f, 5.0f, Canvas::Fade(kWhite, 0.45f));
        }

        void PaintTopBar(Painter& paint) {
            {
                const float arrive = Arrival(0, Pace(), 0.3f);
                Entrance entrance(paint, Smooth(arrive * 1.6f), -(1.0f - OutCubic(arrive)) * 10.0f, 0.0f);
                PaintLogo(paint, kEdge + 8.0f, 20.0f);
                paint.Text({kEdge + 21.0f, 10.0f, 110.0f, 20.0f}, Config::MenuName(), 11.0f, look.text, Align::Left);
            }

            const float arrive = Arrival(2, Pace(), 0.3f);
            Entrance entrance(paint, Smooth(arrive * 1.6f), 0.0f, -(1.0f - OutBack(arrive, 2.0f)) * 8.0f);

            const Rect power{kWidth - kEdge - 22.0f, 9.0f, 22.0f, 22.0f};
            const bool sure = now < leaveUntil;
            {
                Squeeze squeeze(paint, kLeave, power);
                const float flash = sure ? 0.5f + 0.5f * Wave(3.0) : 0.0f;
                if (sure) paint.Glow(power, 11.0f, 4.0f, Canvas::Fade(look.accent, 0.4f + 0.3f * flash), 3);
                paint.Box(power, 11.0f, sure ? look.accent : Canvas::Mix(Canvas::Fade(kBlack, 0.4f), look.accent, squeeze.amount * 0.5f));
                Rim(paint, power, 11.0f, Canvas::Fade(look.accent, sure ? 0.9f : 0.28f + 0.4f * squeeze.amount));
                Ripple(paint, kLeave, power);
                paint.Power(power.MidX(), power.MidY(), 13.0f, sure ? look.onAccent : look.text);
            }
            Listen(0, kLeave, power,
                   [] {
                       if (now < leaveUntil) {
                           leaveUntil = 0.0;
                           Scene::Disconnect();
                           return;
                       }
                       leaveUntil = now + 3.0;
                       Say("Press again to leave the room", 3.0);
                   });

            const Rect find{power.x - 6.0f - 100.0f, 9.0f, 100.0f, 22.0f};
            {
                Squeeze squeeze(paint, kFind, find);
                const bool open = category == kSearch;
                const float focus = open ? 0.5f + 0.5f * Wave(0.9) : 0.0f;
                if (open || squeeze.amount > 0.02f) paint.Glow(find, 11.0f, 4.0f, Canvas::Fade(look.accent, 0.14f + 0.2f * std::max(focus, squeeze.amount)), 3);
                paint.Box(find, 11.0f, Canvas::Mix(Canvas::Fade(kBlack, 0.4f), look.accent, squeeze.amount * 0.25f));
                Rim(paint, find, 11.0f, Canvas::Fade(look.accent, open ? 0.85f : 0.24f + 0.4f * squeeze.amount));
                Ripple(paint, kFind, find);
                paint.Glass(find.x + 11.0f, find.MidY(), 12.0f, open ? look.accent : look.dim);
                const std::string shown = open && !query.empty() ? query : "Search mods";
                paint.Text({find.x + 20.0f, find.y, find.w - 28.0f, find.h}, shown, 7.8f, open && !query.empty() ? look.text : look.dim, Align::Left);
            }
            Listen(0, kFind, find, [] { OpenKeyboard(Typing::Search); });

            const bool update = Online::Outdated();
            const Rect chip{find.x - 6.0f - 54.0f, 12.0f, 54.0f, 16.0f};
            if (update && Ambient()) paint.Glow(chip, 8.0f, 3.0f, Canvas::Fade(look.accent, 0.22f + 0.14f * Wave(0.65)), 3);
            paint.Box(chip, 8.0f, update ? look.accent : Canvas::Fade(kBlack, 0.38f));
            if (!update) Rim(paint, chip, 8.0f, Canvas::Fade(look.accent, 0.2f));
            const bool owner = Online::Role() == Online::kOwner;
            if (owner) paint.Crown(chip.x + 9.0f, chip.MidY(), 9.5f, {1.0f, 0.8f, 0.15f, 1.0f});
            paint.Text(owner ? Rect{chip.x + 16.0f, chip.y, chip.w - 19.0f, chip.h} : chip.Inset(3.0f), Version(), 7.4f, update ? look.onAccent : look.dim);
        }

        void PaintStripGlyph(Painter& paint, const Tab& tab, const Rect& area, const Colour& ink, const Colour& hole) {
            const float size = area.w * 0.66f;
            switch (tab.glyph) {
                case Glyph::Power: paint.Power(area.MidX(), area.MidY(), size, ink); break;
                case Glyph::Star: paint.Star(area.MidX(), area.MidY() + 0.3f, size * 0.46f, true, ink); break;
                case Glyph::Gear: paint.Gear(area.MidX(), area.MidY(), size, ink, hole); break;
                case Glyph::Mark: paint.Symbol(tab.mark, area.MidX(), area.MidY(), size, ink, hole); break;
            }
        }

        void PaintTabs(Painter& paint) {
            const int perPage = TabsPerPage();
            const bool paged = static_cast<int>(strip.size()) > perPage;
            const std::string top = Pages::Top(category);
            int visible = 0;
            for (int i = 0; i < perPage; ++i) {
                if (static_cast<std::size_t>(tabPage * perPage + i) >= strip.size()) break;
                ++visible;
            }

            const float arrowSpace = paged ? 2.0f * (kArrow + kTabGap) : 0.0f;
            const float packed = static_cast<float>(visible) * kTabSize + static_cast<float>(std::max(visible - 1, 0)) * kTabGap + (kTabBig - kTabSize);
            float x = (kWidth - packed - arrowSpace) * 0.5f + (paged ? kArrow + kTabGap : 0.0f);
            const Rect plate{kEdge, kStripY - 17.0f, kWidth - kEdge * 2.0f, 34.0f};
            {
                const float arrive = Arrival(1, Pace(), 0.3f);
                Entrance entrance(paint, Smooth(arrive * 1.6f), 0.0f, 0.0f);
                paint.Box(plate, 12.0f, Canvas::Fade(kBlack, 0.3f));
                Rim(paint, plate, 12.0f, Canvas::Fade(look.accent, 0.12f));
            }

            std::string labelName;
            float labelX = 0.0f;
            float labelPower = 0.0f;
            std::string hoverName;
            float hoverX = 0.0f;
            float hoverPower = 0.0f;

            for (int i = 0; i < visible; ++i) {
                const Tab& tab = strip[static_cast<std::size_t>(tabPage * perPage + i)];
                const bool active = tab.name == top;
                float& grow = tabGrow.try_emplace(tab.name, active ? 1.0f : 0.0f).first->second;
                grow = Animated() ? Approach(grow, active ? 1.0f : 0.0f, 15.0f) : (active ? 1.0f : 0.0f);
                if (active && activeTab != tab.name) {
                    activeTab = tab.name;
                    popAt = now;
                }
                const float width = kTabSize + (kTabBig - kTabSize) * grow;
                const int id = kTab + i;
                const float hovered = Hover(id) * (1.0f - grow);
                const float since = static_cast<float>(now - popAt);
                const float bounce = active && Animated() && since < 0.7f ? std::exp(-6.0f * since) * std::cos(15.0f * since) : 0.0f;
                const float size = width * (1.0f + 0.14f * bounce + 0.06f * hovered);
                const float bob = active && Ambient() ? 0.55f * Wave(0.35) : 0.0f;
                const float rise = -1.6f * hovered - 1.5f * grow + bob;
                const Rect slot{x, kStripY - width * 0.5f, width, width};
                tabCentre[tab.name] = slot.MidX();

                const float arrive = Arrival(3 + i, Pace(), 0.3f);
                Entrance entrance(paint, Smooth(arrive * 1.8f), 0.0f, -(1.0f - OutBack(arrive, 2.6f)) * 14.0f + rise);
                Squeeze squeeze(paint, id, slot);
                const Rect tile{slot.MidX() - size * 0.5f, slot.MidY() - size * 0.5f, size, size};

                const Colour fill = Canvas::Mix(Canvas::Mix(look.panel, tint, 0.14f + 0.2f * hovered), Canvas::Mix(tint, kBlack, 0.5f), grow);
                if (grow > 0.02f) {
                    const float pulse = Ambient() ? 0.5f + 0.5f * Wave(0.6) : 0.5f;
                    paint.Glow(tile, 9.0f, 6.0f, Canvas::Fade(Canvas::Mix(tint, kWhite, 0.15f), (0.38f + 0.2f * pulse) * grow), 4);
                }
                paint.Gradient(tile, size * 0.3f, Canvas::Mix(fill, kWhite, 0.06f), Canvas::Mix(fill, kBlack, grow > 0.5f ? 0.05f : 0.2f));
                if (grow < 0.98f) Rim(paint, tile, size * 0.3f, Canvas::Fade(Canvas::Mix(look.accent, kWhite, hovered * 0.3f), (0.22f + 0.5f * hovered) * (1.0f - grow)));
                Ripple(paint, id, tile);
                const Colour ink = Canvas::Mix(Canvas::Mix(look.text, look.dim, 0.25f * (1.0f - hovered)), Canvas::Readable(Canvas::Mix(tint, kBlack, 0.5f)), grow);
                PaintStripGlyph(paint, tab, tile, ink, fill);

                if (active) {
                    labelName = tab.name;
                    labelX = slot.MidX();
                    labelPower = grow;
                }
                if (hovered > 0.3f) {
                    hoverName = tab.name;
                    hoverX = slot.MidX();
                    hoverPower = hovered;
                }
                const std::string target = tab.name;
                Listen(0, id, slot.Inset(-1.0f), [target] { OpenTop(target); });
                x += width + kTabGap;
            }

            const auto name = [](const std::string& text) {
                if (text == kEnabled) return std::string("Enabled");
                if (text == Pages::kFavourites) return std::string("Favorites");
                return Pages::Label(text);
            };
            const float fade = 1.0f - hoverPower * 0.85f;
            if (!labelName.empty() && fade > 0.02f) paint.Text({labelX - 36.0f, kStripY + kTabBig * 0.5f + 2.5f, 72.0f, 8.0f}, name(labelName), 6.8f, Canvas::Fade(look.text, 0.9f * labelPower * fade));
            if (!hoverName.empty()) {
                const float width = std::min(paint.Width(name(hoverName), 6.8f) + 10.0f, 80.0f);
                const Rect tip{std::clamp(hoverX - width * 0.5f, kEdge, kWidth - kEdge - width), kStripY + kTabBig * 0.5f + 1.5f, width, 10.0f};
                paint.Box(tip, 5.0f, Canvas::Fade(kBlack, 0.7f * hoverPower));
                paint.Text(tip, name(hoverName), 6.8f, Canvas::Fade(look.text, hoverPower));
            }

            if (!paged) return;
            const int count = PageCount(strip.size(), static_cast<std::size_t>(perPage));
            const Rect last{plate.x + 3.0f, kStripY - kArrow * 0.5f, kArrow, kArrow};
            const Rect next{plate.Right() - 3.0f - kArrow, kStripY - kArrow * 0.5f, kArrow, kArrow};
            const Rect areas[2] = {last, next};
            const int ids[2] = {kTabsLast, kTabsNext};
            for (int side = 0; side < 2; ++side) {
                Squeeze squeeze(paint, ids[side], areas[side]);
                paint.Box(areas[side], 6.0f, Lit(Canvas::Fade(kBlack, 0.35f), squeeze.amount));
                Ripple(paint, ids[side], areas[side]);
                paint.Chevron(areas[side].MidX(), areas[side].MidY(), 11.0f, side == 0 ? Way::Left : Way::Right, look.text);
                const int step = side == 0 ? -1 : 1;
                Listen(0, ids[side], areas[side], [step] { TurnTabs(step); }, count > 1 ? "More categories" : "");
            }
        }

        float Reveal(int order, float& slide, float& rise, float& grow) {
            slide = 0.0f;
            rise = 0.0f;
            grow = 1.0f;
            const int kind = Animated() ? Options::transition.Int() : 3;
            if (kind == 3) return 1.0f;
            const float pace = Pace();
            const float since = static_cast<float>(now - transitionStart);
            if (kind == 0) {
                const float raw = (since - 0.034f * pace * static_cast<float>(order)) / (0.26f * pace);
                const float spring = OutBack(raw, 2.1f);
                slide = (1.0f - spring) * 10.0f * static_cast<float>(transitionWay);
                rise = (1.0f - spring) * 7.0f;
                grow = 0.9f + 0.1f * spring;
                return Smooth(raw * 1.6f);
            }
            const float t = Smooth(since / (0.18f * pace));
            if (kind == 1) rise = (1.0f - OutCubic(since / (0.2f * pace))) * 12.0f * static_cast<float>(transitionWay);
            return t;
        }

        struct Grow {
            Painter& paint;
            float zoom;
            float zoomX;
            float zoomY;

            Grow(Painter& paint, const Rect& area, float factor) : paint(paint), zoom(paint.zoom), zoomX(paint.zoomX), zoomY(paint.zoomY) {
                paint.zoom = zoom * factor;
                paint.zoomX = area.MidX();
                paint.zoomY = area.MidY();
            }

            ~Grow() {
                paint.zoom = zoom;
                paint.zoomX = zoomX;
                paint.zoomY = zoomY;
            }
        };

        struct Switch {
            float amount = 0.0f;
            float travel = 0.0f;
            float swing = 0.0f;
            float since = 99.0f;
        };

        Switch Knob(const std::string& key, bool on) {
            auto found = switches.find(key);
            if (found == switches.end()) found = switches.emplace(key, std::pair{on, -10.0}).first;
            if (found->second.first != on) found->second = {on, now};
            const float elapsed = static_cast<float>(now - found->second.second);
            const float p = Animated() ? std::clamp(elapsed / 0.3f, 0.0f, 1.0f) : 1.0f;
            const float colour = Smooth(p * 1.6f);
            Switch result;
            result.amount = on ? colour : 1.0f - colour;
            result.travel = on ? OutBack(p, 1.5f) : 1.0f - OutBack(p, 1.5f);
            result.swing = std::sin(p * kPi);
            result.since = Animated() ? elapsed : 99.0f;
            return result;
        }

        void PaintSwatch(Painter& paint, float x, float y, int theme, float radius) {
            const Palette::Look sample = Palette::Of(theme);
            paint.Disc(x, y, radius + 0.8f, look.dim);
            paint.Disc(x, y, radius, sample.back);
            paint.Arc(x, y, 0.0f, radius, -1.5708f, 1.5708f, sample.accent);
        }

        void PaintEmblem(Painter& paint, float x, float y, float radius, unsigned seed, float spin, const Colour& ink) {
            const float turn = static_cast<float>(seed % 628) * 0.01f + spin;
            const float width = radius * 0.2f;
            switch ((seed >> 5) % 4) {
                case 0:
                    paint.Orbit(x, y, radius, radius * 0.42f, turn, width, ink);
                    paint.Orbit(x, y, radius, radius * 0.42f, turn + kPi / 3.0f, width, ink);
                    paint.Orbit(x, y, radius, radius * 0.42f, turn + kPi * 2.0f / 3.0f, width, ink);
                    paint.Disc(x, y, radius * 0.2f, ink);
                    break;
                case 1:
                    paint.Orbit(x, y, radius, radius * 0.55f, turn, width, ink);
                    paint.Disc(x + std::cos(turn * 2.0f) * radius * 0.7f, y + std::sin(turn * 2.0f) * radius * 0.7f, radius * 0.17f, ink);
                    paint.Disc(x, y, radius * 0.24f, ink);
                    break;
                case 2: {
                    std::vector<std::array<float, 2>> outer;
                    std::vector<std::array<float, 2>> inner;
                    for (int i = 0; i < 6; ++i) {
                        const float angle = turn + kPi / 3.0f * static_cast<float>(i);
                        outer.push_back({x + std::cos(angle) * radius, y + std::sin(angle) * radius});
                        inner.push_back({x + std::cos(angle) * radius * 0.76f, y + std::sin(angle) * radius * 0.76f});
                    }
                    for (int i = 0; i < 6; ++i) {
                        const std::size_t next = static_cast<std::size_t>((i + 1) % 6);
                        const std::size_t at = static_cast<std::size_t>(i);
                        paint.Shape({outer[at], outer[next], inner[next], inner[at]}, ink);
                    }
                    paint.Disc(x, y, radius * 0.2f, ink);
                    break;
                }
                default:
                    paint.Orbit(x, y, radius * 0.95f, radius * 0.95f, 0.0f, width, ink, turn, turn + kPi * 1.5f);
                    paint.Orbit(x, y, radius * 0.5f, radius * 0.5f, 0.0f, width, ink, -turn, -turn + kPi * 1.5f);
                    paint.Disc(x, y, radius * 0.14f, ink);
                    break;
            }
        }

        void PaintArrow(Painter& paint, float x, float y, float size, const Colour& ink) {
            paint.Line(x - size * 0.34f, y, x + size * 0.3f, y, size * 0.13f, ink);
            paint.Chevron(x + size * 0.12f, y, size * 0.95f, Way::Right, ink);
        }

        void PaintStar(Painter& paint, int id, const Rect& area, Mod& mod, bool lit, float hot) {
            const bool on = mod.favourite.load();
            const float lift = Hover(id);
            const float pop = Pressed(id);
            const float radius = (on ? 4.9f : 4.5f) * (1.0f + 0.35f * std::max(pop, 0.0f) + 0.12f * lift);
            const Colour mark = lit ? look.onAccent : look.accent;
            if (on) {
                paint.RadialGlow(area.MidX(), area.MidY(), 10.0f, Canvas::Fade(mark, 0.28f + 0.14f * lift), 10);
                paint.Star(area.MidX(), area.MidY() + 0.3f, radius, true, mark);
            } else {
                paint.Star(area.MidX(), area.MidY() + 0.3f, radius, false, Canvas::Fade(lit ? look.onAccent : look.dim, 0.5f + 0.4f * std::max(lift, hot)));
            }
            Listen(0, id, area, [&mod] {
                mod.favourite = !mod.favourite.load();
                Config::MarkDirty();
                Say(mod.favourite.load() ? "Added to favorites" : "Removed from favorites", 3.0);
            });
        }

        std::string Fit(const Painter& paint, const std::string& text, float size, float width, int lines) {
            std::vector<std::string> words;
            std::string word;
            for (const char c : text) {
                if (c == ' ' || c == '\n') {
                    if (!word.empty()) words.push_back(word);
                    word.clear();
                } else {
                    word += c;
                }
            }
            if (!word.empty()) words.push_back(word);
            std::vector<std::string> rowsOut(1);
            for (std::size_t i = 0; i < words.size(); ++i) {
                const std::string joined = rowsOut.back().empty() ? words[i] : rowsOut.back() + " " + words[i];
                if (!rowsOut.back().empty() && paint.Width(joined, size) > width) {
                    if (static_cast<int>(rowsOut.size()) == lines) {
                        std::string tail = rowsOut.back() + " " + words[i];
                        while (!tail.empty() && paint.Width(tail + "\xE2\x80\xA6", size) > width) {
                            const std::size_t cut = tail.find_last_of(' ');
                            tail = cut == std::string::npos ? std::string() : tail.substr(0, cut);
                        }
                        rowsOut.back() = tail.empty() ? rowsOut.back() + "\xE2\x80\xA6" : tail + "\xE2\x80\xA6";
                        break;
                    }
                    rowsOut.push_back(words[i]);
                } else {
                    rowsOut.back() = joined;
                }
            }
            std::string result;
            for (const std::string& line : rowsOut) result += (result.empty() ? "" : " ") + line;
            return result;
        }

        void PaintCard(Painter& paint, int slot, const Row& row, float base) {
            const int column = slot % kColumns;
            const int line = slot / kColumns;
            const Rect area{kEdge + static_cast<float>(column) * (kCardWidth + kCardGap), kGridY + static_cast<float>(line) * kCardPitch, kCardWidth, kCardHeight};
            float slide = 0.0f;
            float rise = 0.0f;
            float grow = 1.0f;
            const float seen = Reveal(column + line, slide, rise, grow);
            if (seen <= 0.0f) return;
            paint.alpha = base * seen;
            paint.shiftX = slide;
            paint.shiftY = rise;
            Grow entrance(paint, area, grow);

            const bool steps = row.Steps();
            const bool toggle = !steps && !row.fixed;
            const bool link = !row.target.empty();
            const bool plain = !steps && !toggle && !link && !row.ask && !row.click;
            const std::string label = Clean(row);
            const std::string key = category + "/" + label;
            const Colour hot = Canvas::Mix(look.accent, tint, 0.4f);
            const float radius = 8.0f;

            if (steps) {
                Setting* setting = row.setting;
                const Rect less{area.x + 6.0f, area.Bottom() - 6.0f - 14.0f, 22.0f, 14.0f};
                const Rect more{area.Right() - 6.0f - 22.0f, less.y, 22.0f, 14.0f};
                const float lift = std::max(Hover(kLess + slot), Hover(kMore + slot)) * 0.5f;
                paint.Gradient(area, radius, Canvas::Mix(look.row, kWhite, 0.03f), Canvas::Mix(look.panel, kBlack, 0.12f));
                Rim(paint, area, radius, Canvas::Fade(look.accent, 0.14f + 0.3f * lift));
                paint.Text({area.x + 8.0f, area.y + 4.0f, area.w - 16.0f, 11.0f}, label, 8.2f, look.text, Align::Left);
                const int ids[2] = {kLess + slot, kMore + slot};
                const Rect areas[2] = {less, more};
                for (int side = 0; side < 2; ++side) {
                    Squeeze squeeze(paint, ids[side], areas[side]);
                    paint.Box(areas[side], 5.0f, Lit(Canvas::Fade(kBlack, 0.35f), squeeze.amount));
                    Ripple(paint, ids[side], areas[side]);
                    paint.Chevron(areas[side].MidX(), areas[side].MidY(), 10.0f, side == 0 ? Way::Left : Way::Right, look.text);
                    const int direction = side == 0 ? -1 : 1;
                    Listen(0, ids[side], areas[side], [setting, direction] { setting->Step(direction); }, "", true);
                }
                const std::string value = setting->Text();
                auto bump = bumps.find(key);
                if (bump == bumps.end()) bump = bumps.emplace(key, std::pair{value, -10.0}).first;
                else if (bump->second.first != value) bump->second = {value, now};
                const float since = Animated() ? static_cast<float>(now - bump->second.second) / 0.34f : 1.0f;
                const float pulse = since >= 0.0f && since < 1.0f ? std::sin(since * kPi) : 0.0f;
                const Rect text{less.Right() + 3.0f, less.y, more.x - less.Right() - 6.0f, less.h};
                if (pulse > 0.01f) paint.RadialGlow(text.MidX(), text.MidY(), 22.0f * pulse + 6.0f, Canvas::Fade(hot, 0.35f * pulse), 12);
                Grow pop(paint, text, 1.0f + 0.2f * pulse);
                paint.Text(text, value, 8.8f, Canvas::Mix(hot, look.text, 0.35f + 0.4f * (1.0f - pulse)), Align::Centre);
                return;
            }

            const Switch knob = toggle ? Knob(key, row.active) : Switch{};
            const float lift = plain ? 0.0f : Hover(kRow + slot);
            Squeeze squeeze(paint, kRow + slot, area);
            const float lit = category == Category::kPrefabList && row.active ? 1.0f : knob.amount;
            const Colour onTop = Canvas::Mix(hot, kBlack, 0.5f);
            const Colour onBottom = onTop;
            const Colour offTop = Canvas::Mix(Canvas::Mix(look.panel, look.row, 0.5f), tint, 0.07f + 0.1f * lift);
            const Colour offBottom = Canvas::Mix(look.panel, kBlack, 0.3f);

            if (lit > 0.02f) {
                const float breath = Ambient() ? 0.5f + 0.5f * Wave(0.32, static_cast<double>(slot) * 0.17) : 0.5f;
                paint.Glow(area, radius, 5.0f, Canvas::Fade(hot, (0.26f + 0.12f * breath) * lit), 3);
            } else if (lift > 0.02f) {
                paint.Glow(area, radius, 4.0f, Canvas::Fade(hot, 0.2f * lift), 3);
            }
            const Colour top = Canvas::Mix(offTop, onTop, lit);
            const Colour bottom = Canvas::Mix(offBottom, onBottom, lit);
            paint.Gradient(area, radius, plain ? Canvas::Fade(top, 0.55f) : top, plain ? Canvas::Fade(bottom, 0.55f) : bottom);
            if (!plain) {
                Rim(paint, area, radius, Canvas::Mix(Canvas::Fade(hot, 0.2f + 0.45f * lift), Canvas::Fade(kWhite, 0.5f), lit));
                Ripple(paint, kRow + slot, area);
            }
            if (toggle) {
                if (knob.since < 0.6f) {
                    const float t = knob.since / 0.6f;
                    const Rect tile{area.x + 6.0f, area.y + (area.h - 22.0f) * 0.5f, 22.0f, 22.0f};
                    const float burst = OutCubic(t);
                    paint.RadialGlow(tile.MidX(), tile.MidY(), 8.0f + 58.0f * burst, Canvas::Fade(row.active ? kWhite : hot, 0.4f * (1.0f - t) * (1.0f - t)), 18);
                }
            }

            const Colour onInk = Canvas::Readable(onTop);
            const Colour ink = Canvas::Mix(look.text, onInk, lit);
            const Colour quiet = Canvas::Mix(look.dim, Canvas::Fade(onInk, 0.78f), lit);
            float left = area.x + 8.0f;
            float right = area.Right() - 8.0f;

            if (!plain) {
                const Rect tile{area.x + 6.0f, area.y + (area.h - 22.0f) * 0.5f, 22.0f, 22.0f};
                paint.Box(tile, 7.0f, Canvas::Mix(Canvas::Mix(Canvas::Fade(kBlack, 0.34f), hot, 0.1f + 0.14f * lift), Canvas::Fade(kWhite, 0.2f), lit));
                const int theme = category == Pages::kThemes || category == kSearch ? Palette::Find(row.label) : -1;
                if (theme >= 0) {
                    PaintSwatch(paint, tile.MidX(), tile.MidY(), theme, 6.4f);
                } else if (link || row.ask || (row.click && (!row.mod || row.fixed))) {
                    if (row.ask) paint.Text(tile, "Aa", 8.4f, hot);
                    else PaintArrow(paint, tile.MidX() + 0.4f + 1.6f * lift, tile.MidY(), 13.0f, Canvas::Mix(hot, onInk, lit));
                } else {
                    float& phase = spin.try_emplace(key, 0.0f).first->second;
                    phase += frameDelta * (0.12f + 1.1f * lit);
                    PaintEmblem(paint, tile.MidX(), tile.MidY(), 7.2f, Hash(label), Animated() ? phase : 0.0f, Canvas::Mix(hot, onInk, lit));
                }
                left = tile.Right() + 7.0f;
            }
            if (row.mod) right -= 13.0f;
            const Rect words{left, area.y, right - left, area.h};
            const std::string note = row.tooltip;
            if (plain) {
                paint.Text(area.Inset(7.0f), label, 8.0f, look.dim, Align::Left, 2);
            } else if (note.empty()) {
                paint.Text({words.x, area.y + 4.0f, words.w, area.h - 8.0f}, label, 8.8f, ink, Align::Left, 2);
            } else {
                paint.Text({words.x, area.y + 4.5f, words.w, 10.5f}, label, 8.8f, ink, Align::Left);
                const float room = area.Right() - 7.0f - words.x;
                paint.Text({words.x, area.y + 16.0f, room, 15.0f}, Fit(paint, note, 6.3f, room - 1.0f, 2), 6.3f, quiet, Align::Left, 2);
            }
            if (!plain) Listen(0, kRow + slot, area, [choice = row] { Choose(choice); }, "", false, row.mod);
            if (row.mod && !plain) PaintStar(paint, kStar + slot, {area.Right() - 17.0f, area.y + 2.0f, 15.0f, 15.0f}, *row.mod, lit > 0.5f, lift);
            if (plain && !row.tooltip.empty()) Listen(0, kRow + slot, area, [] {}, row.tooltip);
        }

        void PaintHeading(Painter& paint) {
            const bool back = CanReturn();
            backShown = Animated() ? Approach(backShown, back ? 1.0f : 0.0f, 16.0f) : (back ? 1.0f : 0.0f);
            const float titleX = kEdge + 26.0f * backShown;
            const std::string title = category == kSearch ? (query.empty() ? "Search" : "Search: " + query) : Pages::Label(category);
            const float since = Animated() ? static_cast<float>(now - titleStart) / (0.3f * Pace()) : 1.0f;
            const float t = OutBack(since, 1.6f);
            {
                Entrance entrance(paint, Smooth(since * 1.5f), (1.0f - t) * 12.0f * static_cast<float>(titleWay), 0.0f);
                paint.Text({titleX, kTitleY, 230.0f, 19.0f}, title, 16.5f, look.text, Align::Left);
                const float width = std::min(paint.Width(title, 16.5f), 230.0f);
                const float bar = (Animated() ? OutCubic(since * 1.2f) : 1.0f) * std::min(width, 40.0f);
                paint.GradientH({titleX, kTitleY + 20.0f, bar, 1.6f}, 0.8f, Canvas::Fade(tint, 0.95f), Canvas::Fade(tint, 0.0f));
            }
            {
                const float late = Animated() ? Smooth((static_cast<float>(now - titleStart) - 0.07f) / (0.28f * Pace())) : 1.0f;
                Entrance entrance(paint, late, (1.0f - late) * 8.0f * static_cast<float>(titleWay), 0.0f);
                const std::string sub = Subtitle(category);
                if (category == kSearch && !rows.empty()) paint.Text({titleX, kTitleY + 23.0f, 250.0f, 9.0f}, std::to_string(rows.size()) + (rows.size() == 1 ? " result" : " results"), 7.2f, look.dim, Align::Left);
                else paint.Text({titleX, kTitleY + 23.0f, 250.0f, 9.0f}, sub, 7.2f, look.dim, Align::Left);
            }

            if (backShown > 0.02f) {
                const Rect area{kEdge, kTitleY + 1.0f, 20.0f, 20.0f};
                Entrance entrance(paint, backShown, -(1.0f - backShown) * 8.0f, 0.0f);
                Squeeze squeeze(paint, kBack, area);
                paint.Box(area, 10.0f, Canvas::Mix(Canvas::Fade(kBlack, 0.4f), look.accent, squeeze.amount * 0.5f));
                Rim(paint, area, 10.0f, Canvas::Fade(look.accent, 0.25f + 0.4f * squeeze.amount));
                Ripple(paint, kBack, area);
                paint.Chevron(area.MidX() - 1.0f, area.MidY(), 12.0f, Way::Left, look.text);
                if (back) Listen(0, kBack, area, Return);
            }

            bool mods = false;
            int running = 0;
            for (const Row& row : rows) {
                if (!row.mod) continue;
                mods = true;
                if (row.active) ++running;
            }
            if (!mods) return;
            const float counted = Animated() ? Approach(runningShown, static_cast<float>(running), 12.0f) : static_cast<float>(running);
            runningShown = counted;
            const std::string text = std::to_string(running) + " on";
            const float width = paint.Width(text, 7.4f) + 24.0f;
            const Rect chip{kWidth - kEdge - width, kTitleY + 2.0f, width, 16.0f};
            const float glow = std::clamp(counted, 0.0f, 1.0f);
            if (glow > 0.02f) paint.Glow(chip, 8.0f, 3.0f, Canvas::Fade(tint, 0.26f * glow), 3);
            paint.Box(chip, 8.0f, Canvas::Mix(Canvas::Fade(kBlack, 0.4f), tint, 0.5f * glow));
            Rim(paint, chip, 8.0f, Canvas::Fade(tint, 0.2f + 0.5f * glow));
            const float beat = Ambient() && running > 0 ? 0.6f + 0.4f * Wave(1.1) : 0.6f;
            paint.Disc(chip.x + 8.5f, chip.MidY(), 2.0f + 0.5f * beat * glow, Canvas::Mix(look.dim, kWhite, glow));
            paint.Text({chip.x + 14.0f, chip.y, chip.w - 17.0f, chip.h}, text, 7.4f, Canvas::Mix(look.dim, look.text, glow), Align::Left);
        }

        float WrapHue(float hue) {
            hue -= std::floor(hue);
            return hue;
        }

        float PickerHue() {
            return WrapHue(static_cast<float>(Options::itemHue.Int()) / 255.0f + 0.5f);
        }

        float PickerSaturation() {
            return std::clamp(static_cast<float>(Options::itemSaturation.Int()) / 100.0f, 0.0f, 1.0f);
        }

        float PickerValue() {
            return std::clamp(static_cast<float>(Options::itemBrightness.Int()) / 100.0f, 0.0f, 1.0f);
        }

        void SetPickerColor(float hue, float saturation, float value) {
            hue = WrapHue(hue);
            saturation = std::clamp(saturation, 0.0f, 1.0f);
            value = std::clamp(value, 0.0f, 1.0f);
            if (saturation < 0.0005f) hue = 0.0f;

            Options::itemHue.Set(std::round(WrapHue(hue + 0.5f) * 255.0f));
            Options::itemSaturation.Set(std::round(saturation * 100.0f));
            Options::itemBrightness.Set(std::round(value * 100.0f));
        }

        std::array<float, 3> RgbToHsv(float red, float green, float blue) {
            const float high = std::max({red, green, blue});
            const float low = std::min({red, green, blue});
            const float span = high - low;
            float hue = 0.0f;
            const float saturation = high <= 0.000001f ? 0.0f : span / high;
            if (span > 0.000001f) {
                if (high == red) hue = std::fmod((green - blue) / span, 6.0f);
                else if (high == green) hue = (blue - red) / span + 2.0f;
                else hue = (red - green) / span + 4.0f;
                hue = WrapHue(hue / 6.0f);
            }
            return {hue, saturation, high};
        }

        std::array<float, 3> RgbToHsl(float red, float green, float blue) {
            const float high = std::max({red, green, blue});
            const float low = std::min({red, green, blue});
            const float span = high - low;
            const float lightness = (high + low) * 0.5f;
            float hue = 0.0f;
            float saturation = 0.0f;
            if (span > 0.000001f) {
                saturation = span / (1.0f - std::fabs(2.0f * lightness - 1.0f));
                if (high == red) hue = std::fmod((green - blue) / span, 6.0f);
                else if (high == green) hue = (blue - red) / span + 2.0f;
                else hue = (red - green) / span + 4.0f;
                hue = WrapHue(hue / 6.0f);
            }
            return {hue, saturation, lightness};
        }

        std::array<float, 3> HslToRgb(float hue, float saturation, float lightness) {
            hue = WrapHue(hue);
            saturation = std::clamp(saturation, 0.0f, 1.0f);
            lightness = std::clamp(lightness, 0.0f, 1.0f);
            const float chroma = (1.0f - std::fabs(2.0f * lightness - 1.0f)) * saturation;
            const float sector = hue * 6.0f;
            const float secondary = chroma * (1.0f - std::fabs(std::fmod(sector, 2.0f) - 1.0f));
            const float offset = lightness - chroma * 0.5f;
            float red = 0.0f;
            float green = 0.0f;
            float blue = 0.0f;
            if (sector < 1.0f) { red = chroma; green = secondary; }
            else if (sector < 2.0f) { red = secondary; green = chroma; }
            else if (sector < 3.0f) { green = chroma; blue = secondary; }
            else if (sector < 4.0f) { green = secondary; blue = chroma; }
            else if (sector < 5.0f) { red = secondary; blue = chroma; }
            else { red = chroma; blue = secondary; }
            return {red + offset, green + offset, blue + offset};
        }

        std::array<float, 3> PickerRgb() {
            const Colour colour = Hsv(PickerHue(), PickerSaturation(), PickerValue(), 1.0f);
            return {colour[0], colour[1], colour[2]};
        }

        std::string PickerHex() {
            const auto rgb = PickerRgb();
            char text[16];
            std::snprintf(text, sizeof(text), "#%02X%02X%02X",
                          static_cast<int>(std::lround(rgb[0] * 255.0f)),
                          static_cast<int>(std::lround(rgb[1] * 255.0f)),
                          static_cast<int>(std::lround(rgb[2] * 255.0f)));
            return text;
        }

        std::string PickerRgbText() {
            const auto rgb = PickerRgb();
            char text[48];
            std::snprintf(text, sizeof(text), "R %03d  G %03d  B %03d",
                          static_cast<int>(std::lround(rgb[0] * 255.0f)),
                          static_cast<int>(std::lround(rgb[1] * 255.0f)),
                          static_cast<int>(std::lround(rgb[2] * 255.0f)));
            return text;
        }

        std::string PickerHslText() {
            const auto rgb = PickerRgb();
            const auto hsl = RgbToHsl(rgb[0], rgb[1], rgb[2]);
            char text[48];
            std::snprintf(text, sizeof(text), "H %03d  S %02d%%  L %02d%%",
                          static_cast<int>(std::lround(hsl[0] * 360.0f)),
                          static_cast<int>(std::lround(hsl[1] * 100.0f)),
                          static_cast<int>(std::lround(hsl[2] * 100.0f)));
            return text;
        }

        bool ParseHexColor(const std::string& input, std::array<float, 3>& rgb) {
            std::string digits;
            for (unsigned char ch : input) {
                if (std::isspace(ch)) continue;
                if (ch == '#') {
                    if (!digits.empty()) return false;
                    continue;
                }
                if (!std::isxdigit(ch)) return false;
                digits.push_back(static_cast<char>(ch));
            }
            if (digits.size() == 3) {
                const std::string shortHex = digits;
                digits.clear();
                for (char ch : shortHex) {
                    digits.push_back(ch);
                    digits.push_back(ch);
                }
            } else if (digits.size() == 8) {
                digits.resize(6);
            }
            if (digits.size() != 6) return false;

            const auto nibble = [](char ch) -> int {
                if (ch >= '0' && ch <= '9') return ch - '0';
                if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
                if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
                return -1;
            };
            int channels[3]{};
            for (int i = 0; i < 3; ++i) {
                const int high = nibble(digits[static_cast<std::size_t>(i) * 2]);
                const int low = nibble(digits[static_cast<std::size_t>(i) * 2 + 1]);
                if (high < 0 || low < 0) return false;
                channels[i] = high * 16 + low;
            }
            rgb = {channels[0] / 255.0f, channels[1] / 255.0f, channels[2] / 255.0f};
            return true;
        }

        bool ParseTriplet(const std::string& input, std::array<float, 3>& values) {
            const char* cursor = input.c_str();
            int count = 0;
            while (*cursor && count < 3) {
                const unsigned char ch = static_cast<unsigned char>(*cursor);
                if (std::isdigit(ch) || *cursor == '-' || *cursor == '+' || *cursor == '.') {
                    char* end = nullptr;
                    const float value = std::strtof(cursor, &end);
                    if (end != cursor) {
                        values[static_cast<std::size_t>(count++)] = value;
                        cursor = end;
                        continue;
                    }
                }
                ++cursor;
            }
            return count == 3;
        }

        void SetPickerFromRgb(const std::array<float, 3>& rgb) {
            const auto hsv = RgbToHsv(rgb[0], rgb[1], rgb[2]);
            SetPickerColor(hsv[0], hsv[1], hsv[2]);
        }

        void OpenColorInput(int kind) {
            if (kind == 0) {
                asking = {"HEX Color", PickerHex().substr(1), [](const std::string& text) {
                    std::array<float, 3> rgb{};
                    if (!ParseHexColor(text, rgb)) {
                        Runtime::Notify("Color Picker", "Enter a 3 or 6 digit HEX color, like FFFFFF.");
                        return;
                    }
                    SetPickerFromRgb(rgb);
                }};
            } else if (kind == 1) {
                asking = {"RGB Color", PickerRgbText(), [](const std::string& text) {
                    std::array<float, 3> rgb{};
                    if (!ParseTriplet(text, rgb) || rgb[0] < 0.0f || rgb[0] > 255.0f ||
                        rgb[1] < 0.0f || rgb[1] > 255.0f || rgb[2] < 0.0f || rgb[2] > 255.0f) {
                        Runtime::Notify("Color Picker", "Enter red, green and blue from 0 to 255, separated by spaces.");
                        return;
                    }
                    SetPickerFromRgb({rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f});
                }};
            } else {
                const auto rgb = PickerRgb();
                const auto hsl = RgbToHsl(rgb[0], rgb[1], rgb[2]);
                char initial[48];
                std::snprintf(initial, sizeof(initial), "%d %d %d",
                              static_cast<int>(std::lround(hsl[0] * 360.0f)),
                              static_cast<int>(std::lround(hsl[1] * 100.0f)),
                              static_cast<int>(std::lround(hsl[2] * 100.0f)));
                asking = {"HSL Color", initial, [](const std::string& text) {
                    std::array<float, 3> values{};
                    if (!ParseTriplet(text, values) || values[0] < 0.0f || values[0] > 360.0f ||
                        values[1] < 0.0f || values[1] > 100.0f || values[2] < 0.0f || values[2] > 100.0f) {
                        Runtime::Notify("Color Picker", "Enter hue 0-360, saturation 0-100 and lightness 0-100.");
                        return;
                    }
                    SetPickerFromRgb(HslToRgb(values[0] / 360.0f, values[1] / 100.0f, values[2] / 100.0f));
                }};
            }
            OpenKeyboard(Typing::Name);
        }

        void PaintColorInput(Painter& paint, int id, const Rect& area, const char* label, int kind, float base) {
            const float lift = Hover(id);
            Squeeze squeeze(paint, id, area);
            const Colour top = Canvas::Mix(look.row, look.accent, 0.08f + 0.2f * lift + 0.16f * squeeze.amount);
            const Colour bottom = Canvas::Mix(look.panel, kBlack, 0.2f);
            paint.Gradient(area, 6.0f, Canvas::Fade(top, base), Canvas::Fade(bottom, base));
            Rim(paint, area, 6.0f, Canvas::Fade(look.accent, 0.2f + 0.32f * lift));
            Ripple(paint, id, area);
            paint.Text(area.Inset(3.0f), label, 7.6f, Canvas::Fade(look.text, base), Align::Centre);
            Listen(0, id, area, [kind] { OpenColorInput(kind); },
                   kind == 0 ? "Type a HEX color such as FFFFFF" :
                   kind == 1 ? "Type RGB values: 255 255 255" : "Type HSL values: 210 50 50");
        }

        void PaintColorPage(Painter& paint, float base) {
            paint.alpha = base;
            paint.shiftX = 0.0f;
            paint.shiftY = 0.0f;

            constexpr float kCx = 77.0f;
            constexpr float kCy = 160.0f;
            constexpr float kRadius = 48.0f;
            constexpr int kHueSlices = 48;
            constexpr int kSatBands = 8;
            const float slice = 2.0f * kPi / static_cast<float>(kHueSlices);
            const float hue = PickerHue();
            const float saturation = PickerSaturation();
            const float value = PickerValue();

            for (int band = 0; band < kSatBands; ++band) {
                const float inner = kRadius * static_cast<float>(band) / static_cast<float>(kSatBands);
                const float outer = kRadius * static_cast<float>(band + 1) / static_cast<float>(kSatBands);
                const float bandSaturation = (static_cast<float>(band) + 0.5f) / static_cast<float>(kSatBands);
                for (int hueIndex = 0; hueIndex < kHueSlices; ++hueIndex) {
                    const float from = static_cast<float>(hueIndex) * slice;
                    paint.Arc(kCx, kCy, inner, outer, from, from + slice,
                              Hsv((static_cast<float>(hueIndex) + 0.5f) / static_cast<float>(kHueSlices), bandSaturation, value, base), slice);
                }
            }
            paint.Arc(kCx, kCy, kRadius, kRadius + 1.5f, 0.0f, 2.0f * kPi, Canvas::Fade(kWhite, 0.72f * base), 0.12f);
            paint.Disc(kCx, kCy, kRadius / static_cast<float>(kSatBands), Hsv(hue, 0.0f, value, base));

            const Colour selected = Hsv(hue, saturation, value, 1.0f);
            const float markerAngle = hue * 2.0f * kPi;
            const float markerX = kCx + std::cos(markerAngle) * kRadius * saturation;
            const float markerY = kCy - std::sin(markerAngle) * kRadius * saturation;
            paint.Disc(markerX, markerY, 6.7f, Canvas::Fade(kBlack, base));
            paint.Disc(markerX, markerY, 4.9f, Canvas::Fade(kWhite, base));
            paint.Disc(markerX, markerY, 2.8f, Canvas::Fade(selected, base));
            paint.Text({20.0f, 105.0f, 114.0f, 11.0f}, "HUE + SATURATION", 7.4f, look.dim, Align::Centre);

            ListenDrag(0, kColorWheel, {kCx - kRadius - 4.0f, kCy - kRadius - 4.0f, (kRadius + 4.0f) * 2.0f, (kRadius + 4.0f) * 2.0f},
                       [=](float x, float y) {
                           float dx = (x - kCx) / kRadius;
                           float dy = (kCy - y) / kRadius;
                           const float distance = std::hypot(dx, dy);
                           const float nextSaturation = std::clamp(distance, 0.0f, 1.0f);
                           if (distance > 1.0f) {
                               dx /= distance;
                               dy /= distance;
                           }
                           float nextHue = std::atan2(dy, dx) / (2.0f * kPi);
                           if (nextHue < 0.0f) nextHue += 1.0f;
                           SetPickerColor(nextHue, nextSaturation, PickerValue());
                       }, "Drag to choose hue and saturation");

            const Rect preview{141.0f, 108.0f, 241.0f, 40.0f};
            paint.Gradient(preview, 8.0f, Canvas::Mix(look.panel, look.row, 0.35f), Canvas::Mix(look.panel, kBlack, 0.18f));
            Rim(paint, preview, 8.0f, Canvas::Fade(look.accent, 0.36f));
            const Rect swatch{148.0f, 113.0f, 30.0f, 30.0f};
            paint.Gradient(swatch, 6.0f, selected, selected);
            paint.Frame(swatch, 6.0f, 1.0f, Canvas::Fade(kWhite, 0.75f));
            paint.Text({185.0f, 111.0f, 190.0f, 11.0f}, "HEX " + PickerHex(), 7.8f, look.text, Align::Left);
            paint.Text({185.0f, 123.0f, 190.0f, 11.0f}, PickerRgbText(), 7.1f, look.text, Align::Left);
            paint.Text({185.0f, 135.0f, 190.0f, 11.0f}, PickerHslText(), 7.1f, look.dim, Align::Left);

            PaintColorInput(paint, kColorHex, {141.0f, 153.0f, 74.0f, 22.0f}, "HEX", 0, base);
            PaintColorInput(paint, kColorRgb, {224.0f, 153.0f, 74.0f, 22.0f}, "RGB", 1, base);
            PaintColorInput(paint, kColorHsl, {307.0f, 153.0f, 75.0f, 22.0f}, "HSL", 2, base);

            const Row* held = nullptr;
            const Row* all = nullptr;
            for (const Row& row : rows) {
                if (!row.mod) continue;
                if (row.mod->name == "Color Held Item") held = &row;
                else if (row.mod->name == "Color All Items") all = &row;
            }
            const Rect buttons[2] = {{141.0f, 181.0f, 116.0f, 35.0f}, {266.0f, 181.0f, 116.0f, 35.0f}};
            const int ids[2] = {kColorHeld, kColorAll};
            const Row* actions[2] = {held, all};
            for (int i = 0; i < 2; ++i) {
                if (!actions[i]) continue;
                const Row& row = *actions[i];
                const bool available = !row.mod || row.mod->available.load();
                const float lift = Hover(ids[i]);
                Squeeze squeeze(paint, ids[i], buttons[i]);
                const Colour top = Canvas::Mix(look.row, look.accent, 0.08f + 0.2f * lift + 0.16f * squeeze.amount);
                const Colour bottom = Canvas::Mix(look.panel, kBlack, 0.24f);
                paint.Gradient(buttons[i], 8.0f, Canvas::Fade(top, available ? base : 0.45f * base), Canvas::Fade(bottom, available ? base : 0.45f * base));
                Rim(paint, buttons[i], 8.0f, Canvas::Fade(look.accent, available ? 0.24f + 0.32f * lift : 0.1f));
                Ripple(paint, ids[i], buttons[i]);
                paint.Text(buttons[i].Inset(4.0f), Clean(row), 8.0f, Canvas::Fade(look.text, available ? base : 0.4f * base), Align::Centre, 2);
                if (available) Listen(0, ids[i], buttons[i], [choice = row] { Choose(choice); }, row.tooltip);
            }
        }

        void PaintList(Painter& paint, float base) {
            if (category == Category::kItemColor) {
                PaintColorPage(paint, base);
                return;
            }
            for (int i = 0; i < kPerPage; ++i) {
                const std::size_t index = static_cast<std::size_t>(page * kPerPage + i);
                if (index >= rows.size()) break;
                PaintCard(paint, i, rows[index], base);
            }
            paint.alpha = base;
            paint.shiftX = 0.0f;
            paint.shiftY = 0.0f;
            if (!rows.empty()) return;
            const std::string empty = category != kSearch ? "Nothing here yet" : query.empty() ? "Type to search every mod and setting" : "Nothing matches \"" + query + "\"";
            const float cx = kWidth * 0.5f;
            const float cy = kGridY + 36.0f;
            const float bob = Ambient() ? 2.0f * Wave(0.4) : 0.0f;
            paint.RadialGlow(cx, cy + bob, 34.0f, Canvas::Fade(tint, 0.2f), 16);
            paint.Drop(cx, cy + bob, 22.0f, Canvas::Fade(tint, 0.85f));
            paint.Text({kEdge + 20.0f, cy + 24.0f, kWidth - kEdge * 2.0f - 40.0f, 24.0f}, empty, 8.8f, look.dim, Align::Centre, 2);
        }

        void PaintFooter(Painter& paint) {
            const int count = PageCount(rows.size(), kPerPage);
            const Rect forward{kWidth - kEdge - 22.0f, kFooterY, 22.0f, kFooterHeight};
            const bool many = count > 1;
            const float dotsWidth = many ? (count <= kDots ? static_cast<float>(count) * 9.0f + 6.0f : 46.0f) : 0.0f;
            const Rect back{kWidth - kEdge - 44.0f - dotsWidth - 4.0f, kFooterY, 22.0f, kFooterHeight};
            const int ids[2] = {kPageLast, kPageNext};
            const Rect areas[2] = {back, forward};
            if (many) {
                for (int side = 0; side < 2; ++side) {
                    Squeeze squeeze(paint, ids[side], areas[side]);
                    paint.Box(areas[side], 8.0f, Lit(Canvas::Fade(kBlack, 0.38f), squeeze.amount));
                    Rim(paint, areas[side], 8.0f, Canvas::Fade(look.accent, 0.2f + 0.4f * squeeze.amount));
                    Ripple(paint, ids[side], areas[side]);
                    paint.Chevron(areas[side].MidX(), areas[side].MidY(), 11.0f, side == 0 ? Way::Left : Way::Right, look.text);
                    const int step = side == 0 ? -1 : 1;
                    Listen(0, ids[side], areas[side], [step] { TurnPage(step); });
                }
                const float span = back.Right() + 2.0f;
                if (count <= kDots) {
                    float x = span + 3.0f;
                    for (int i = 0; i < count; ++i) {
                        const float on = Chosen(kDot + i, i == page);
                        const float width = 3.6f + 6.0f * on;
                        paint.Box({x, kFooterY + kFooterHeight * 0.5f - 1.8f, width, 3.6f}, 1.8f, Canvas::Mix(Canvas::Fade(look.dim, 0.5f), tint, on));
                        x += width + 3.0f;
                    }
                } else {
                    paint.Text({span, kFooterY, dotsWidth, kFooterHeight}, std::to_string(page + 1) + " / " + std::to_string(count), 7.8f, look.dim);
                }
            }
            std::string line = now < hintUntil ? hint : "";
            if (line.empty() && Online::Outdated()) line = "Update available: open the Blooded.AC Launcher and press Update";
            const float fade = hint.empty() || now >= hintUntil ? 1.0f : Smooth(static_cast<float>(hintUntil - now) / 0.4f);
            paint.Text({kEdge + 2.0f, kFooterY, (many ? back.x : kWidth - kEdge) - kEdge - 8.0f, kFooterHeight}, line, 7.2f, Canvas::Fade(look.dim, fade), Align::Left, 2);
        }

        std::array<float, 2> Perimeter(const Rect& rect, float radius, float s) {
            const float horizontal = rect.w - radius * 2.0f;
            const float vertical = rect.h - radius * 2.0f;
            const float arc = kPi * 0.5f * radius;
            const float lengths[8] = {horizontal, arc, vertical, arc, horizontal, arc, vertical, arc};
            float total = 0.0f;
            for (const float length : lengths) total += length;
            s = std::fmod(s, total);
            int part = 0;
            while (part < 7 && s > lengths[part]) s -= lengths[part++];
            const float f = lengths[part] > 0.0f ? s / lengths[part] : 0.0f;
            switch (part) {
                case 0: return {rect.x + radius + horizontal * f, rect.y};
                case 1: return {rect.Right() - radius + std::sin(f * kPi * 0.5f) * radius, rect.y + radius - std::cos(f * kPi * 0.5f) * radius};
                case 2: return {rect.Right(), rect.y + radius + vertical * f};
                case 3: return {rect.Right() - radius + std::cos(f * kPi * 0.5f) * radius, rect.Bottom() - radius + std::sin(f * kPi * 0.5f) * radius};
                case 4: return {rect.Right() - radius - horizontal * f, rect.Bottom()};
                case 5: return {rect.x + radius - std::sin(f * kPi * 0.5f) * radius, rect.Bottom() - radius + std::cos(f * kPi * 0.5f) * radius};
                case 6: return {rect.x, rect.Bottom() - radius - vertical * f};
                default: return {rect.x + radius - std::cos(f * kPi * 0.5f) * radius, rect.y + radius - std::sin(f * kPi * 0.5f) * radius};
            }
        }

        void PaintSky(Painter& paint, const Rect& whole, int salt) {
            constexpr int kStars = 24;
            constexpr float kReach = 62.0f;
            constexpr float kDrift = 12.0f;
            const float t = Ambient() ? static_cast<float>(std::fmod(now, 600.0)) : 0.0f;
            std::array<std::array<float, 2>, kStars> at{};
            for (int i = 0; i < kStars; ++i) {
                const float margin = kDrift + 4.0f;
                const float baseX = margin + Seed(i, salt + 11) * (whole.w - margin * 2.0f);
                const float baseY = margin + Seed(i, salt + 12) * (whole.h - margin * 2.0f);
                at[i] = {baseX + kDrift * std::sin(t * (0.12f + 0.3f * Seed(i, salt + 15)) + Seed(i, salt + 13) * 6.28f),
                         baseY + kDrift * std::cos(t * (0.12f + 0.3f * Seed(i, salt + 16)) + Seed(i, salt + 14) * 6.28f)};
            }

            const Colour ink = Canvas::Mix(tint, Canvas::Brightness(look.back) > 0.5f ? kBlack : kWhite, 0.45f);
            std::vector<std::pair<int, int>> drawn;
            for (int i = 0; i < kStars; ++i) {
                int best[2] = {-1, -1};
                float near[2] = {kReach, kReach};
                for (int j = 0; j < kStars; ++j) {
                    if (j == i) continue;
                    const float d = std::hypot(at[i][0] - at[j][0], at[i][1] - at[j][1]);
                    if (d < near[0]) {
                        near[1] = near[0];
                        best[1] = best[0];
                        near[0] = d;
                        best[0] = j;
                    } else if (d < near[1]) {
                        near[1] = d;
                        best[1] = j;
                    }
                }
                for (int k = 0; k < 2; ++k) {
                    if (best[k] < 0) continue;
                    const std::pair<int, int> link{std::min(i, best[k]), std::max(i, best[k])};
                    if (std::find(drawn.begin(), drawn.end(), link) != drawn.end()) continue;
                    drawn.push_back(link);
                    paint.Line(at[i][0], at[i][1], at[best[k]][0], at[best[k]][1], 0.45f, Canvas::Fade(ink, 0.55f * (1.0f - near[k] / kReach)));
                }
            }
            for (int i = 0; i < kStars; ++i) {
                const float twinkle = Ambient() ? 0.8f + 0.2f * std::sin(t * (0.5f + Seed(i, salt + 17)) + Seed(i, salt + 18) * 6.28f) : 0.9f;
                paint.Star(at[i][0], at[i][1], 1.1f + 1.7f * Seed(i, salt + 19), true, Canvas::Fade(ink, twinkle));
            }
        }

        void PaintShell(Painter& paint, float width, float height, int salt) {
            const Rect whole{0.0f, 0.0f, width, height};
            paint.Vignette(whole, kCorner, Canvas::Mix(look.back, tint, 0.3f), look.back);
            PaintSky(paint, whole, salt);
            paint.Frame(whole, kCorner, 1.3f, Canvas::Fade(tint, 0.45f));
        }

        void PaintRule(Painter& paint) {
            if (!Ambient()) return;
            const Rect rule{kEdge + 4.0f, kStripY + 17.0f + 1.0f, kWidth - kEdge * 2.0f - 8.0f, 0.0f};
            constexpr float kPeriod = 5.5f;
            constexpr float kSweep = 1.2f;
            const float t = static_cast<float>(std::fmod(now + 1.0, static_cast<double>(kPeriod))) / kSweep;
            if (t < 0.0f || t >= 1.0f) return;
            const float centre = rule.x - 20.0f + (rule.w + 40.0f) * OutCubic(t);
            constexpr int kSlices = 12;
            constexpr float kSlice = 3.6f;
            for (int i = 0; i < kSlices; ++i) {
                const float u = (static_cast<float>(i) - (kSlices - 1) * 0.5f) / (kSlices * 0.5f);
                const float x0 = std::max(centre + (static_cast<float>(i) - kSlices * 0.5f) * kSlice, rule.x);
                const float x1 = std::min(centre + (static_cast<float>(i) + 1.0f - kSlices * 0.5f) * kSlice, rule.Right());
                if (x1 <= x0) continue;
                paint.Box({x0, rule.y, x1 - x0, 0.8f}, 0.0f, Canvas::Fade(tint, (1.0f - std::abs(u)) * (1.0f - t * 0.5f) * 0.75f));
            }
        }

        void PaintBanBoard() {
            Canvas::Mesh& mesh = meshes[0];
            mesh.Clear();
            Painter paint(mesh, Pack::LoadFont());
            paint.unit = kUnit;
            paint.originX = kWidth * 0.5f;
            paint.originY = kHeight * 0.5f;
            paint.down = true;
            paint.alpha = 1.0f;

            paint.Box({0.0f, 0.0f, kWidth, kHeight}, 0.0f, kBlack);

            const float pulse = Animated() ? 0.5f + 0.5f * Wave(0.65) : 0.7f;
            const Colour danger = Canvas::Mix(look.accent, {1.0f, 0.035f, 0.08f, 1.0f}, 0.62f);
            const Rect card{22.0f, 28.0f, kWidth - 44.0f, kHeight - 56.0f};

            paint.Glow(card, 13.0f, 5.0f, Canvas::Fade(danger, 0.12f + 0.08f * pulse), 4);
            paint.Gradient(card, 13.0f, Canvas::Mix(look.panel, {0.12f, 0.015f, 0.025f, 1.0f}, 0.35f),
                Canvas::Mix(look.back, kBlack, 0.4f));
            paint.Frame(card, 13.0f, 1.1f, Canvas::Fade(danger, 0.62f + 0.22f * pulse));
            paint.GradientH({card.x + 1.5f, card.y + 1.5f, card.w - 3.0f, 3.0f}, 1.5f,
                Canvas::Fade(danger, 0.95f), Canvas::Fade(danger, 0.08f));

            const std::string reason = Online::BanReason().empty() ? "No reason provided" : Online::BanReason();
            std::string time;
            if (Online::PermanentBan()) {
                time = "PERMANENT";
            } else {
                const int total = Online::BanRemainingSeconds();
                const int days = total / 86400;
                const int hours = (total / 3600) % 24;
                const int minutes = (total / 60) % 60;
                const int seconds = total % 60;
                time = std::to_string(days) + "d  " + std::to_string(hours) + "h  "
                    + std::to_string(minutes) + "m  " + std::to_string(seconds) + "s";
            }

            paint.Text({card.x + 14.0f, card.y + 15.0f, card.w - 28.0f, 10.0f},
                "BLOODED.AC  /  ACCESS RESTRICTED", 7.4f, Canvas::Fade(danger, 0.95f), Align::Centre);
            paint.Text({card.x + 12.0f, card.y + 34.0f, card.w - 24.0f, 27.0f},
                "YOU ARE BANNED", 19.0f, kWhite, Align::Centre);
            paint.Text({card.x + 12.0f, card.y + 59.0f, card.w - 24.0f, 13.0f},
                "FROM USING BLOODED.AC", 9.0f, Canvas::Fade(kWhite, 0.76f), Align::Centre);
            paint.GradientH({card.x + 28.0f, card.y + 81.0f, card.w - 56.0f, 0.8f}, 0.4f,
                Canvas::Fade(danger, 0.0f), Canvas::Fade(danger, 0.7f));

            const Rect reasonBox{card.x + 14.0f, card.y + 91.0f, card.w - 28.0f, 30.0f};
            paint.Box(reasonBox, 6.0f, Canvas::Fade(kBlack, 0.35f));
            paint.Text({reasonBox.x + 7.0f, reasonBox.y + 3.0f, reasonBox.w - 14.0f, 8.0f},
                "REASON", 6.8f, Canvas::Fade(danger, 1.0f), Align::Left);
            paint.Text({reasonBox.x + 7.0f, reasonBox.y + 12.0f, reasonBox.w - 14.0f, 15.0f},
                reason, 8.3f, kWhite, Align::Left, 2);

            const Rect timeBox{card.x + 14.0f, card.y + 127.0f, card.w - 28.0f, 27.0f};
            paint.Box(timeBox, 6.0f, Canvas::Fade(kBlack, 0.42f));
            paint.Text({timeBox.x + 7.0f, timeBox.y + 3.0f, 48.0f, 8.0f},
                "TIME LEFT", 6.8f, Canvas::Fade(danger, 1.0f), Align::Left);
            paint.Text({timeBox.x + 58.0f, timeBox.y + 2.0f, timeBox.w - 65.0f, 20.0f},
                time, 10.0f, kWhite, Align::Right);

            paint.Text({card.x + 10.0f, card.y + 160.0f, card.w - 20.0f, 9.0f},
                "PRESS MENU TO HIDE  •  YOUR BAN REMAINS ACTIVE", 6.1f,
                Canvas::Fade(look.text, 0.55f), Align::Centre);
        }

        void PaintBoard(float base) {
            Canvas::Mesh& mesh = meshes[0];
            mesh.Clear();
            Painter paint(mesh, Pack::LoadFont());
            paint.unit = kUnit;
            paint.originX = kWidth * 0.5f;
            paint.originY = kHeight * 0.5f;
            paint.down = true;
            paint.alpha = base;
            PaintShell(paint, kWidth, kHeight, 0);
            PaintRule(paint);
            PaintTopBar(paint);
            PaintTabs(paint);
            PaintHeading(paint);
            PaintList(paint, base);
            PaintFooter(paint);
        }

        std::string Cased(const std::string& key) {
            if (caps == Caps::Off || key.size() != 1) return key;
            return std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(key[0]))));
        }

        void TypingEnded(bool keep) {
            const Typing was = typing;
            typing = Typing::None;
            if (was == Typing::Name && keep && !typed.empty() && asking.done) asking.done(typed);
            if (was == Typing::Search && !keep) Return();
            nextRefresh = now;
        }

        void Typed() {
            if (typing != Typing::Search) return;
            query = typed;
            page = 0;
            switches.clear();
            nextRefresh = now;
        }

        void PressKey(const std::string& key) {
            if (typed.size() >= kLongestText) return;
            typed += Cased(key);
            if (caps == Caps::Once) caps = Caps::Off;
            Typed();
        }

        void Key(Painter& paint, int id, const Rect& area, const std::string& label, bool strong, std::function<void()> press, bool repeat = false) {
            Squeeze squeeze(paint, id, area);
            if (strong) {
                if (squeeze.amount > 0.02f) paint.Glow(area, 5.0f, 2.6f, Canvas::Fade(look.accent, 0.28f * std::min(squeeze.amount * 2.0f, 1.0f)), 3);
                GlossAccent(paint, area, 5.0f, look.accent);
            } else {
                Gloss(paint, area, 5.0f, Lit(look.row, squeeze.amount));
            }
            Ripple(paint, id, area);
            if (!label.empty()) paint.Text(area.Inset(2.0f), label, label.size() > 1 ? 8.4f : 11.0f, strong ? look.onAccent : look.text);
            Listen(1, id, area, std::move(press), "", repeat);
        }

        void PaintKeys(float base) {
            Canvas::Mesh& mesh = meshes[1];
            mesh.Clear();
            if (typing == Typing::None) return;
            Painter paint(mesh, Pack::LoadFont());
            paint.unit = kUnit;
            paint.originX = kWidth * 0.5f;
            paint.originY = kKeysHeight * 0.5f;
            paint.down = true;
            paint.alpha = base;
            const float arrive = Animated() ? OutCubic(static_cast<float>(now - keysStart) / (0.24f * Pace())) : 1.0f;
            Entrance entrance(paint, Smooth(arrive * 1.5f), 0.0f, (1.0f - arrive) * 12.0f);
            PaintShell(paint, kWidth, kKeysHeight, 40);

            const Rect field{kEdge, 8.0f, kWidth - kEdge * 2.0f, 26.0f};
            const float focus = Animated() ? 0.5f + 0.5f * Wave(0.8) : 1.0f;
            paint.Glow(field, 7.0f, 3.0f, Canvas::Fade(look.accent, 0.1f + 0.14f * focus), 3);
            paint.Box(field, 7.0f, look.panel);
            paint.Frame(field, 7.0f, 1.0f, Canvas::Fade(look.accent, 0.7f + 0.3f * focus));
            const std::string prompt = typing == Typing::Search ? "Search" : asking.title;
            const float promptWidth = std::min(paint.Width(prompt, 7.6f), 90.0f);
            paint.Text({field.x + 8.0f, field.y, promptWidth, field.h}, prompt, 7.6f, look.dim, Align::Left);
            const Rect line{field.x + 14.0f + promptWidth, field.y, field.w - 24.0f - promptWidth, field.h};
            const float size = paint.Text(line, typed, 12.0f, look.text, Align::Left);
            const float blink = Animated() ? std::clamp(0.5f + 1.1f * Wave(1.0, 0.25), 0.0f, 1.0f) : (std::fmod(now, 1.0) < 0.55 ? 1.0f : 0.0f);
            if (blink > 0.01f) {
                const float caret = std::min(line.x + paint.Width(typed, size) + 1.2f, line.Right());
                paint.Box({caret, field.y + 6.0f, 1.3f, field.h - 12.0f}, 0.0f, Canvas::Fade(look.accent, blink));
            }

            constexpr const char* letters[4] = {"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm.-_"};
            for (int band = 0; band < 4; ++band) {
                for (int column = 0; column < 10; ++column) {
                    const std::string key(1, letters[band][column]);
                    const Rect area{kEdge + static_cast<float>(column) * (kKeyWidth + kKeyGap), kKeysTop + static_cast<float>(band) * (kKeyHeight + kKeyGap), kKeyWidth, kKeyHeight};
                    Key(paint, kKey + band * 10 + column, area, Cased(key), false, [key] { PressKey(key); });
                }
            }
            const float y = kKeysTop + 4.0f * (kKeyHeight + kKeyGap);
            float x = kEdge;
            const auto place = [&](float width) {
                const Rect area{x, y, width, kKeyHeight};
                x += width + kKeyGap;
                return area;
            };
            Key(paint, kShift, place(42.0f), caps == Caps::Locked ? "CAPS" : "Shift", caps != Caps::Off, [] { caps = caps == Caps::Off ? Caps::Once : caps == Caps::Once ? Caps::Locked : Caps::Off; });
            Key(paint, kKey + 40, place(27.0f), "<", false, [] { PressKey("<"); });
            Key(paint, kKey + 41, place(27.0f), ">", false, [] { PressKey(">"); });
            Key(paint, kSpace, place(100.0f), "Space", false, [] { PressKey(" "); });
            const Rect erase = place(36.0f);
            Key(paint, kErase, erase, "", false,
                [] {
                    if (typed.empty()) return;
                    typed.pop_back();
                    while (!typed.empty() && (static_cast<unsigned char>(typed.back()) & 0xC0) == 0x80) typed.pop_back();
                    Typed();
                },
                true);
            paint.Erase(erase.MidX(), erase.MidY(), 17.0f, look.text, look.row);
            Key(paint, kCancel, place(44.0f), "Cancel", false, [] { TypingEnded(false); });
            Key(paint, kDone, place(44.0f), "Done", true, [] { TypingEnded(true); });
        }

        Vector3 FrontOf(float distance, Quaternion& rotation) {
            const Pose body = Scene::BodyPose();
            const Vector3 forward = Scene::Turn(body.rotation, {0, 0, 1});
            rotation = Scene::Look(forward) * Scene::Euler(270, 180, 90);
            return body.position + forward * distance + Vector3(0, typing == Typing::None ? 0.12f : 0.2f, 0);
        }

        void Float() {
            Quaternion rotation;
            const Vector3 position = FrontOf(0.5f, rotation);
            anchor->Detach();
            anchor->SetWorld(position, rotation);
            floating = true;
            gliding = false;
        }

        void PaintCoach() {
            Canvas::Mesh& mesh = meshes[2];
            mesh.Clear();
            if (!coachCard) return;
            Painter paint(mesh, Pack::LoadFont());
            paint.unit = kUnit;
            paint.originX = kWidth * 0.5f;
            paint.originY = Coach::kHeight * 0.5f;
            paint.down = true;
            const std::vector<Rect> areas = Coach::Paint(paint, *coachCard, look, kWidth, now,
                [](int choice) { return Pressed(kCoachChoice + choice); });
            for (std::size_t i = 0; i < areas.size() && i < coachCard->choices.size(); ++i) {
                Listen(2, kCoachChoice + static_cast<int>(i), areas[i], coachCard->choices[i].press);
            }
        }

        void OpenKeyboard(Typing purpose) {
            if (typing == Typing::None) keysStart = now;
            typing = purpose;
            typed = purpose == Typing::Name ? asking.text.substr(0, kLongestText) : "";
            caps = Caps::Off;
            if (purpose == Typing::Search) SetCategory(kSearch);
            if (!floating) Float();
        }

        void FollowBody(float delta) {
            Quaternion facing;
            const Vector3 target = FrontOf(0.5f, facing);
            const Pose place = anchor->World();
            Vector3 position = place.position;
            Quaternion rotation = place.rotation;
            if (Vector3::Distance(position, target) > 1.2f) gliding = true;
            position.y = Mix(position.y, target.y, std::min(delta * 1.5f, 1.0f));
            if (gliding) {
                const float t = std::min(delta * 6.0f, 1.0f);
                position = Vector3::Lerp(position, target, t);
                rotation = Scene::Blend(rotation, facing, t);
                gliding = Vector3::Distance(position, target) >= 0.05f;
            }
            anchor->SetWorld(position, rotation);
        }

        void PlaceOnHand() {
            const float side = attachedLeft ? 1.0f : -1.0f;
            const Quaternion base = attachedLeft ? Scene::Euler(315, 345, 180) : Scene::Euler(315, 15, 0);
            const Quaternion tilt = Scene::Euler(Options::handTilt.Float(), Options::handTurn.Float(), Options::handRoll.Float());
            const Vector3 moved(Options::handX.Float() * side, Options::handY.Float(), Options::handZ.Float());
            const Vector3 aboveHand(-kTowardsFace, 0.0f, kHeight * kUnit * 0.5f * Options::menuSize.Float() - kGripOverlap);
            anchor->SetLocal(Vector3(0.06f * side, 0.05f, 0.06f) + Scene::Turn(base, aboveHand) + moved, base * tilt);
        }

        Vector3 PointerOffset() { return {0.0f, Options::pointerHeight.Float(), Options::pointerReach.Float()}; }

        bool PointerIsLeft(int pointer) { return pointer == 0 ? !attachedLeft : attachedLeft; }

        void Attach() {
            attachedLeft = !Options::rightHanded.On();
            anchor->Attach(attachedLeft);
            for (int i = 0; i < 2; ++i) pointers[i]->Attach(PointerIsLeft(i));
            floating = false;
            for (Finger& finger : fingers) finger = {};
        }

        void Discard() {
            widgets.clear();
            hover.clear();
            hoverWant.clear();
            hovered[0] = hovered[1] = -1;
            tabGrow.clear();
            tabCentre.clear();
            activeTab.clear();
            for (auto& board : boards) board.reset();
            for (auto& pointer : pointers) pointer.reset();
            anchor.reset();
            phase = Phase::Closed;
            typing = Typing::None;
            wanted = false;
            floating = false;
        }

        bool Alive() {
            const auto alive = [](const auto& object) { return object && object->Alive(); };
            return alive(anchor) && std::all_of(std::begin(boards), std::end(boards), alive) && alive(pointers[0]) && alive(pointers[1]);
        }

        float BoardTall(int board) { return board == 0 ? kHeight : board == 1 ? kKeysHeight : Coach::kHeight; }

        Vector3 BoardPlace(int board) {
            if (board == 0) return {};
            const float drop = (kHeight + BoardTall(board)) * 0.5f + kKeysGap;
            return {0.0f, 0.0f, (board == 1 ? -drop : drop) * kUnit};
        }

        void Prepare() {
            if (anchor && !Alive()) {
                const bool reopen = wanted;
                Discard();
                wanted = reopen;
            }
            if (anchor) return;
            anchor = std::make_unique<Holder>(false);
            for (auto& pointer : pointers) pointer = std::make_unique<Holder>(true);
            for (auto& board : boards) board = std::make_unique<Surface>(*anchor);
            Attach();
            anchor->SetActive(false);
            for (auto& pointer : pointers) pointer->SetActive(false);
            if (category.empty()) {
                category = Pages::Remembered();
                if (category == Pages::kMain) category = Home();
                history = {category};
            }
            Refresh();
        }

        float OpenTime() {
            if (!Animated()) return 0.0f;
            constexpr float times[] = {0.3f, 0.17f, 0.14f, 0.0f};
            return times[std::clamp(Options::openAnimation.Int(), 0, 3)] * Pace();
        }

        void Shape(float amount, bool opening, float pop) {
            const int kind = Animated() ? std::clamp(Options::openAnimation.Int(), 0, 3) : 3;
            constexpr float kTiny = 0.0001f;
            Vector3 scale(1, 1, 1);
            shown = 1.0f;
            if (kind == 0) {
                const float size = std::max(pop, kTiny);
                scale = {size, size, 1.0f};
                shown = std::min(amount * 2.0f, 1.0f);
            } else if (kind == 1) {
                scale.y = std::max(amount, kTiny);
                shown = std::min(amount * 2.5f, 1.0f);
            } else if (kind == 2) {
                shown = amount;
            } else {
                shown = amount >= 1.0f || opening ? 1.0f : 0.0f;
            }
            const Quaternion facing(0.5f, 0.5f, 0.5f, 0.5f);
            for (int i = 0; i < 2; ++i) boards[i]->SetLocal(BoardPlace(i), facing, scale);
            boards[2]->SetLocal(BoardPlace(2), facing, {1, 1, 1});
            pointers[0]->SetScale(Options::pointerSize.Float() * 0.002f * std::max(amount, kTiny));
        }

        void Begin(Phase next) {
            phase = next;
            phaseStart = now;
        }

        void StepPhase() {
            if (phase == Phase::Closed && wanted) {
                if (floating) Float();
                else if (attachedLeft == Options::rightHanded.On()) Attach();
                anchor->SetActive(true);
                pointers[0]->SetActive(true);
                Refresh();
                StartTransition(1);
                for (Finger& finger : fingers) finger = {};
                hover.clear();
                hoverWant.clear();
                hovered[0] = hovered[1] = -1;
                tabGrow.clear();
                washAt = now;
                if (!tintPlaced) hint.clear();
                if (std::none_of(strip.begin(), strip.end(), [](const Tab& tab) { return tab.glyph == Glyph::Star; })) Say("Press the star on a mod to favorite it", 7.0);
                openedAt = now;
                titleStart = now;
                Sound::MenuOpened();
                Begin(Phase::Opening);
            } else if (phase == Phase::Open && !wanted) {
                Sound::MenuClosed();
                Begin(Phase::Closing);
            }
            if (phase == Phase::Closed) return;
            if (phase == Phase::Open) {
                Shape(1.0f, true, 1.0f);
                return;
            }
            const float duration = OpenTime();
            const float t = duration <= 0.0f ? 1.0f : std::min(static_cast<float>(now - phaseStart) / duration, 1.0f);
            const bool opening = phase == Phase::Opening;
            const float eased = opening ? Smooth(t) : 1.0f - Smooth(t);
            const bool springy = opening && Animated() && Options::openAnimation.Int() == 0;
            Shape(eased, opening, springy ? OutBack(t, 1.45f) : eased);
            if (t < 1.0f) return;
            Begin(opening ? Phase::Open : Phase::Closed);
            if (opening) return;
            anchor->SetActive(false);
            for (auto& pointer : pointers) pointer->SetActive(false);
            typing = Typing::None;
        }

        void Fire(Widget& widget, int pointer, bool repeated) {
            lastPress = now;
            pressedAt[widget.id] = now;
            pressX[widget.id] = fingers[pointer].x;
            if (!repeated && pointer == 0 && gripHeld && widget.favourite) {
                widget.favourite->favourite = !widget.favourite->favourite.load();
                Config::MarkDirty();
                Say(widget.favourite->favourite.load() ? "Added to favorites" : "Removed from favorites", 3.0);
            } else {
                if (!widget.hint.empty()) Say(widget.hint);
                const std::function<void()> press = widget.press;
                if (press) press();
            }
            Scene::Vibrate(PointerIsLeft(pointer), Options::haptics.Float(), repeated ? 0.03f : 0.1f);
            Sound::Pressed();
            nextRefresh = std::min(nextRefresh, now + 0.02);
        }

        void Feel(int pointer) {
            Finger& finger = fingers[pointer];
            const bool left = PointerIsLeft(pointer);
            const Pose hand = Scene::HandPose(left);
            const Vector3 point = hand.position + Scene::Turn(hand.rotation, PointerOffset() * hand.scale);
            const float radius = (pointer == 0 ? Options::pointerSize.Float() * 0.002f : 0.01f) * 0.5f * hand.scale;
            const Scene::Matrix base = anchor->World().World();
            const Quaternion facing(0.5f, 0.5f, 0.5f, 0.5f);

            Widget* under = nullptr;
            bool touching = false;
            bool near = false;
            int over = -1;
            for (int board = 0; board < 3 && !touching; ++board) {
                if (board == 1 && typing == Typing::None) continue;
                if (board == 2 && !coachCard) continue;
                const Scene::Matrix world = base * Scene::Matrix::From(BoardPlace(board), facing, {1, 1, 1});
                Vector3 local;
                if (!world.Inside(point, local)) continue;
                const float size = std::sqrt(world.x.x * world.x.x + world.x.y * world.x.y + world.x.z * world.x.z);
                const float tall = BoardTall(board);
                float x = local.x / kUnit + kWidth * 0.5f;
                float y = tall * 0.5f - local.y / kUnit;
                const float depth = -local.z / kUnit - radius / std::max(size, 0.0001f) / kUnit;
                const Rect whole{-6.0f, -6.0f, kWidth + 12.0f, tall + 12.0f};
                if (!whole.Has(x, y)) continue;
                near = true;
                const bool through = finger.known && finger.armed && finger.depth > kTouch && depth < -kBehind;
                if (through) {
                    const float t = finger.depth / (finger.depth - depth);
                    x = Mix(finger.x, x, t);
                    y = Mix(finger.y, y, t);
                }
                finger.x = x;
                finger.y = y;
                finger.depth = depth;
                finger.known = true;
                if (depth > -kBehind && depth <= kHover) {
                    const float closeness = depth <= kTouch ? 1.0f : 1.0f - (depth - kTouch) / (kHover - kTouch);
                    for (const Widget& widget : widgets) {
                        if (widget.board != board || !widget.area.Has(x, y)) continue;
                        over = widget.id;
                        float& want = hoverWant[widget.id];
                        want = std::max(want, 0.3f + 0.7f * closeness);
                    }
                }
                if (!through && (depth > kTouch || depth < -kBehind)) {
                    if (depth > kRelease || depth < -kBehind) finger.armed = true;
                    continue;
                }
                touching = true;
                for (Widget& widget : widgets) {
                    if (widget.board == board && widget.area.Has(x, y)) under = &widget;
                }
            }
            if (over != hovered[pointer]) {
                if (over >= 0 && Animated() && Options::hoverTicks.On() && now - lastPress > 0.12 && now - hoverTickAt[pointer] > 0.05) {
                    Scene::Vibrate(left, std::min(Options::haptics.Float() * 0.45f, 1.0f), 0.012f);
                    hoverTickAt[pointer] = now;
                }
                hovered[pointer] = over;
            }
            if (!near) {
                finger.armed = true;
                finger.known = false;
            }
            if (!touching) {
                finger.held = -1;
                return;
            }
            if (finger.armed) {
                if (under && (under->press || under->drag) && now - lastPress < 0.08) return;
                finger.armed = false;
                finger.held = -1;
                if (!under) return;
                finger.held = under->id;
                finger.nextHold = now + 0.5;
                if (under->drag) {
                    lastPress = now;
                    under->drag(finger.x, finger.y);
                    return;
                }
                if (!under->press) {
                    finger.held = -1;
                    return;
                }
                Fire(*under, pointer, false);
                return;
            }
            if (!under || under->id != finger.held) {
                finger.held = -1;
                return;
            }
            if (under->drag) {
                under->drag(finger.x, finger.y);
                return;
            }
            if (!under->repeat || !Options::holdRepeat.On() || now < finger.nextHold) return;
            finger.nextHold = std::max(finger.nextHold + 0.09, now);
            Fire(*under, pointer, true);
        }

        void ReadMenuButton(bool down) {
            const bool pressed = down && !buttonBefore;
            buttonBefore = down;
            if (typing != Typing::None) return;
            if (!Options::toggleMenu.On()) wanted = down;
            else if (pressed) wanted = !wanted;
        }

        void Place(float delta) {
            const bool shouldFloat = typing != Typing::None || Options::placement.Int() == 1;
            if (shouldFloat && !floating) Float();
            else if (!shouldFloat && floating) Attach();
            if (floating) FollowBody(delta);
            else PlaceOnHand();
            anchor->SetScale(Options::menuSize.Float());
        }
    }

    bool IsOpen() { return wanted || phase != Phase::Closed; }

    Screen Look() { return {phase == Phase::Open && wanted, typing != Typing::None, category, query, page, tabPage}; }

    void Show(const std::string& name) {
        if (typing == Typing::None && category != name) OpenTop(name);
    }

    void Teach(std::optional<Card> next) {
        coachCard = std::move(next);
        if (anchor && coachCard) {
            anchor->SetActive(true);
            pointers[0]->SetActive(true);
        }
        if (anchor && !coachCard && phase == Phase::Closed && !wanted) {
            anchor->SetActive(false);
            for (auto& pointer : pointers) pointer->SetActive(false);
        }
    }

    void Close() {
        if (anchor) Discard();
        wanted = false;
        buttonBefore = false;
    }

    void Tick(const Buttons& buttons) {
        now = Runtime::Now();
        const float delta = static_cast<float>(std::clamp(now - lastTick, 0.0, 0.1));
        lastTick = now;
        frameDelta = std::max(delta, 0.001f);
        if (Online::Banned()) {
            const bool pressed = buttons.menu && !buttonBefore;
            buttonBefore = buttons.menu;
            if (!banOverlay) {
                banOverlay = true;
                wanted = true;
            } else if (pressed) {
                wanted = !wanted;
            }
            typing = Typing::None;
            widgets.clear();
            if (!wanted) {
                if (anchor) {
                    anchor->SetActive(false);
                    for (auto& pointer : pointers) pointer->SetActive(false);
                    for (auto& board : boards) board->SetActive(false);
                }
                return;
            }
            if (anchor && !Alive()) Discard();
            Prepare();
            Place(delta);
            anchor->SetActive(true);
            phase = Phase::Open;
            shown = 1.0f;
            for (auto& pointer : pointers) pointer->SetActive(false);
            boards[1]->SetActive(false);
            PaintBanBoard();
            boards[0]->Draw(meshes[0]);
            return;
        }
        if (banOverlay) {
            banOverlay = false;
            Close();
        }
        gripHeld = buttons.menuGrip;
        ReadMenuButton(buttons.menu);
        if (phase == Phase::Closed && !wanted && !coachCard) {
            if (anchor && !Alive()) Discard();
            return;
        }
        Prepare();
        if (phase != Phase::Closed || wanted || coachCard) Place(delta);
        for (int i = 0; i < 2; ++i) pointers[i]->SetLocal(PointerOffset(), {0, 0, 0, 1});
        pointers[1]->SetScale(0.01f);
        StepPhase();
        if (phase == Phase::Closed && !coachCard) return;
        if (phase == Phase::Closed && coachCard) {
            anchor->SetActive(true);
            pointers[0]->SetActive(true);
            Shape(1.0f, true, 1.0f);
        }
        look = Palette::Current();
        {
            const std::string top = Pages::Top(category);
            const auto at = std::find_if(strip.begin(), strip.end(), [&](const Tab& tab) { return tab.name == top; });
            const Colour want = TintFor(at == strip.end() ? 0 : static_cast<int>(at - strip.begin()));
            tint = !tintPlaced || !Animated() ? want : Canvas::Mix(tint, want, 1.0f - std::exp(-4.5f * frameDelta));
            tintPlaced = true;
        }
        StepHover();
        for (auto& pointer : pointers) pointer->SetColour({look.accent[0], look.accent[1], look.accent[2]});
        pointers[1]->SetActive(floating);
        if (now >= nextRefresh) Refresh();
        widgets.clear();
        if (phase != Phase::Closed) {
            PaintBoard(shown);
            PaintKeys(shown);
        }
        PaintCoach();
        if (phase == Phase::Open || coachCard) {
            Feel(0);
            if (floating) Feel(1);
        }
        boards[0]->SetActive(phase != Phase::Closed);
        boards[1]->SetActive(phase != Phase::Closed && typing != Typing::None);
        boards[2]->SetActive(coachCard.has_value());
        for (int i = 0; i < 3; ++i) boards[i]->Draw(meshes[i]);
    }
}
