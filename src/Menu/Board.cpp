#include "HandMenu.hpp"
#include "Canvas.hpp"
#include "Core.hpp"
#include "Online.hpp"
#include "Pages.hpp"
#include "Palette.hpp"
#include "Scene.hpp"
#include "Sound.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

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
        constexpr float kWidth = 340.0f;
        constexpr float kHeight = 236.0f;
        constexpr float kKeysHeight = 174.0f;
        constexpr float kKeysGap = 8.0f;
        constexpr float kGripOverlap = 0.008f;
        constexpr float kTowardsFace = 0.03f;
        constexpr float kEdge = 8.0f;
        constexpr float kHeader = 36.0f;
        constexpr float kSideWidth = 84.0f;
        constexpr float kListX = kEdge + kSideWidth + 6.0f;
        constexpr float kListWidth = kWidth - kListX - kEdge;
        constexpr float kListY = 42.0f;
        constexpr float kRowHeight = 21.4f;
        constexpr float kRowPitch = 23.8f;
        constexpr int kRows = 7;
        constexpr int kTabs = 9;
        constexpr float kTabPitch = 21.3f;
        constexpr float kTabHeight = 19.0f;
        constexpr float kFooterY = kListY + kRows * kRowPitch + 1.0f;
        constexpr float kFooterHeight = 19.0f;
        constexpr float kKeyWidth = 29.6f;
        constexpr float kKeyHeight = 22.0f;
        constexpr float kKeyGap = 3.0f;
        constexpr float kKeysTop = 42.0f;
        constexpr float kTouch = 2.0f;
        constexpr float kRelease = 9.0f;
        constexpr float kBehind = 45.0f;
        constexpr float kHover = 55.0f;
        constexpr float kPi = 3.14159265f;
        constexpr std::size_t kLongestText = 30;

        enum Id {
            kBack = 1,
            kFavourite,
            kEnabledMods,
            kSettings,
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
        };

        enum class Phase { Closed, Opening, Open, Closing };
        enum class Typing { None, Search, Name };
        enum class Caps { Off, Once, Locked };

        struct Widget {
            int id = 0;
            int board = 0;
            Rect area;
            std::function<void()> press;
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
        std::unique_ptr<Surface> boards[2];
        Canvas::Mesh meshes[2];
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

        struct Glide {
            bool placed = false;
            float y = 0.0f;
            float alpha = 0.0f;
        };
        Glide tabGlide;

        bool attachedLeft = true;
        bool floating = false;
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

        int TabsPerPage() { return static_cast<int>(tabs.size()) > kTabs ? kTabs - 1 : kTabs; }

        void Say(const std::string& text, double seconds = 6.0) {
            hint = text;
            hintUntil = now + seconds;
        }

        void Refresh() {
            nextRefresh = now + 0.2;
            tabs = TabNames();
            rows = CurrentRows();
            if (category == Pages::kFavourites && rows.empty()) {
                category = Home();
                history = {category};
                page = 0;
                Pages::Remember(category);
                rows = CurrentRows();
            }
            page = std::clamp(page, 0, PageCount(rows.size(), kRows) - 1);
            tabPage = std::clamp(tabPage, 0, PageCount(tabs.size(), static_cast<std::size_t>(TabsPerPage())) - 1);
        }

        void StartTransition(int way) {
            transitionStart = now;
            transitionWay = way;
        }

        void SetCategory(std::string next, bool remember = true) {
            if (next == Pages::kMain) next = Home();
            pageMemory[category] = page;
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
            const auto tab = std::find(tabs.begin(), tabs.end(), Pages::Top(category));
            if (tab != tabs.end()) tabPage = static_cast<int>(tab - tabs.begin()) / TabsPerPage();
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
            const int count = PageCount(rows.size(), kRows);
            if (count < 2) return;
            page = (page + step + count) % count;
            switches.clear();
            StartTransition(step);
        }

        void TurnTabs(int step) {
            const int count = PageCount(tabs.size(), static_cast<std::size_t>(TabsPerPage()));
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
                paint.zoom = zoom * (1.0f - 0.07f * press + 0.02f * lift);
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

        void Shine(Painter& paint, const Rect& area, float offset) {
            if (!Ambient()) return;
            constexpr float kPeriod = 4.2f;
            constexpr float kSweep = 0.8f;
            const float t = static_cast<float>(std::fmod(now + static_cast<double>(offset), static_cast<double>(kPeriod))) / kSweep;
            if (t < 0.0f || t >= 1.0f) return;
            const float centre = area.x - 6.0f + (area.w + 12.0f) * Smooth(t);
            constexpr int kSlices = 5;
            constexpr float kSlice = 3.0f;
            for (int i = 0; i < kSlices; ++i) {
                const float u = (static_cast<float>(i) - (kSlices - 1) * 0.5f) / (kSlices * 0.5f);
                const float x = centre + (static_cast<float>(i) - (kSlices - 1) * 0.5f) * kSlice;
                const float edge = std::clamp(std::min(x - area.x, area.Right() - x) / 9.0f, 0.0f, 1.0f);
                const float strength = (1.0f - std::abs(u)) * edge * 0.26f;
                if (strength <= 0.003f) continue;
                paint.Box({x - kSlice * 0.5f, area.y + 1.6f, kSlice, area.h - 3.2f}, 0.0f, Canvas::Fade({1.0f, 1.0f, 1.0f, 1.0f}, strength));
            }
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

        Colour Lit(const Colour& fill, float amount) { return Canvas::Mix(fill, look.accent, amount * 0.55f); }

        void Icon(Painter& paint, int id, const Rect& area, bool chosen, bool usable, std::function<void()> press, const std::string& tip, const std::function<void(const Colour&)>& draw) {
            const float arrive = Arrival(id, Pace(), 0.26f);
            Entrance entrance(paint, Smooth(arrive * 1.7f), 0.0f, -(1.0f - OutBack(arrive, 2.4f)) * 9.0f);
            Squeeze squeeze(paint, id, area);
            const float selected = Chosen(id, chosen);
            const Colour fill = Canvas::Mix(Lit(look.row, squeeze.amount), look.accent, selected);
            if (usable && selected > 0.02f) paint.Glow(area, 6.0f, 3.2f, Canvas::Fade(look.accent, 0.32f * selected), 3);
            Gloss(paint, area, 6.0f, usable ? fill : Canvas::Fade(fill, 0.4f));
            if (usable) Ripple(paint, id, area);
            draw(usable ? Canvas::Mix(look.text, look.onAccent, selected) : Canvas::Fade(look.dim, 0.6f));
            if (usable) Listen(0, id, area, std::move(press), tip);
        }

        void PaintHeader(Painter& paint) {
            const std::string top = Pages::Top(category);
            const Rect back{kEdge, 7.0f, 24.0f, 22.0f};
            Icon(paint, kBack, back, false, CanReturn(), Return, "", [&](const Colour& ink) { paint.Chevron(back.MidX() - 1.0f, back.MidY(), 15.0f, Way::Left, ink); });

            const float textX = back.Right() + 7.0f;
            const std::string title = category == kSearch ? (query.empty() ? "Search" : "Search: " + query) : Pages::Label(category);
            {
                const float since = Animated() ? static_cast<float>(now - titleStart) / (0.26f * Pace()) : 1.0f;
                const float t = OutCubic(since);
                Entrance entrance(paint, Smooth(since * 1.4f), (1.0f - t) * 9.0f * static_cast<float>(titleWay), 0.0f);
                paint.Text({textX, 5.0f, 112.0f, 9.0f}, Path(), 7.6f, look.dim, Align::Left);
                paint.Text({textX, 14.0f, 112.0f, 16.0f}, title, 13.5f, look.text, Align::Left);
            }

            const bool update = Online::Outdated();
            const Rect chip{154.0f, 10.0f, 52.0f, 16.0f};
            {
                const float chipArrive = Arrival(7, Pace(), 0.26f);
                Entrance chipEntrance(paint, Smooth(chipArrive * 1.7f), 0.0f, -(1.0f - OutBack(chipArrive, 2.4f)) * 9.0f);
                if (update && Ambient()) paint.Glow(chip, 8.0f, 3.0f, Canvas::Fade(look.accent, 0.22f + 0.14f * Wave(0.65)), 3);
                paint.Box(chip, 8.0f, update ? look.accent : look.panel);
                const bool owner = Online::Role() == Online::kOwner;
                if (owner) paint.Crown(chip.x + 9.0f, chip.MidY(), 9.5f, {1.0f, 0.8f, 0.15f, 1.0f});
                paint.Text(owner ? Rect{chip.x + 16.0f, chip.y, chip.w - 19.0f, chip.h} : chip.Inset(3.0f), Version(), 7.6f, update ? look.onAccent : look.dim);
            }

            float x = kWidth - kEdge - 22.0f * 5.0f - 2.6f * 4.0f;
            const auto next = [&x] {
                const Rect area{x, 7.0f, 22.0f, 22.0f};
                x += 24.6f;
                return area;
            };
            const Rect star = next();
            Icon(paint, kFavourite, star, top == Pages::kFavourites, true,
                 [] {
                     if (Pages::Rows(Pages::kFavourites).empty()) Say("No favorites yet. Hold your grip and press a mod to add it");
                     else OpenTop(Pages::kFavourites);
                 },
                 "Favorite mods", [&](const Colour& ink) { paint.Star(star.MidX(), star.MidY() + 0.4f, 7.2f, true, ink); });
            const Rect tick = next();
            Icon(paint, kEnabledMods, tick, top == kEnabled, true, [] { OpenTop(kEnabled); }, "Mods that are on", [&](const Colour& ink) { paint.Tick(tick.MidX(), tick.MidY(), 17.0f, ink); });
            const Rect gear = next();
            const bool settings = top == Pages::kSettings;
            Icon(paint, kSettings, gear, settings, true, [] { OpenTop(Pages::kSettings); }, "Settings",
                 [&](const Colour& ink) { paint.Gear(gear.MidX(), gear.MidY(), 17.0f, ink, Canvas::Mix(look.row, look.accent, Chosen(kSettings, settings))); });
            const Rect glass = next();
            Icon(paint, kFind, glass, category == kSearch, true, [] { OpenKeyboard(Typing::Search); }, "Search every mod and setting",
                 [&](const Colour& ink) { paint.Glass(glass.MidX(), glass.MidY(), 15.0f, ink); });
            const Rect power = next();
            const bool sure = now < leaveUntil;
            Icon(paint, kLeave, power, sure, true,
                 [] {
                     if (now < leaveUntil) {
                         leaveUntil = 0.0;
                         Scene::Disconnect();
                         return;
                     }
                     leaveUntil = now + 3.0;
                     Say("Press again to leave the room", 3.0);
                 },
                 "", [&](const Colour& ink) { paint.Power(power.MidX(), power.MidY(), 16.0f, ink); });
        }

        void PaintTabs(Painter& paint) {
            const int perPage = TabsPerPage();
            const std::string top = Pages::Top(category);
            int visible = 0;
            int chosenSlot = -1;
            for (int i = 0; i < perPage; ++i) {
                const std::size_t index = static_cast<std::size_t>(tabPage * perPage + i);
                if (index >= tabs.size()) break;
                ++visible;
                if (tabs[index] == top) chosenSlot = i;
            }

            const float targetY = kListY + static_cast<float>(std::max(chosenSlot, 0)) * kTabPitch;
            if (chosenSlot >= 0 && (!tabGlide.placed || !Animated())) {
                tabGlide.y = targetY;
                tabGlide.alpha = 1.0f;
                tabGlide.placed = true;
            } else if (chosenSlot >= 0) {
                tabGlide.y = Approach(tabGlide.y, targetY, 17.0f);
                tabGlide.alpha = Approach(tabGlide.alpha, 1.0f, 14.0f);
            } else {
                tabGlide.alpha = Animated() ? Approach(tabGlide.alpha, 0.0f, 14.0f) : 0.0f;
            }

            const auto tabArea = [](int i) { return Rect{kEdge, kListY + static_cast<float>(i) * kTabPitch, kSideWidth, kTabHeight}; };
            const auto tabEntrance = [&](Painter& target, int i) {
                const float arrive = Arrival(i, Pace(), 0.26f);
                return Entrance(target, Smooth(arrive * 1.6f), -(1.0f - OutBack(arrive, 1.6f)) * 12.0f, 0.0f);
            };

            for (int i = 0; i < visible; ++i) {
                const Rect area = tabArea(i);
                Entrance entrance = tabEntrance(paint, i);
                Squeeze squeeze(paint, kTab + i, area);
                Gloss(paint, area, 6.0f, Lit(look.panel, squeeze.amount));
            }

            if (tabGlide.alpha > 0.01f) {
                const float delta = targetY - tabGlide.y;
                const float stretch = std::clamp(std::abs(delta) * 0.45f, 0.0f, 10.0f);
                const Rect pill{kEdge, tabGlide.y - (delta < 0.0f ? stretch : 0.0f), kSideWidth, kTabHeight + stretch};
                const float arrive = Arrival(std::max(chosenSlot, 0), Pace(), 0.26f);
                Entrance entrance(paint, Smooth(arrive * 1.6f) * tabGlide.alpha, -(1.0f - OutBack(arrive, 1.6f)) * 12.0f, 0.0f);
                paint.Glow(pill, 6.0f, 3.4f, Canvas::Fade(look.accent, 0.3f), 3);
                GlossAccent(paint, pill, 6.0f, look.accent);
                Shine(paint, pill, 0.0f);
            }

            for (int i = 0; i < visible; ++i) {
                const std::string name = tabs[static_cast<std::size_t>(tabPage * perPage + i)];
                const Rect area = tabArea(i);
                const float coverage = std::clamp(1.0f - std::abs(tabGlide.y - area.y) / kTabPitch, 0.0f, 1.0f) * tabGlide.alpha;
                Entrance entrance = tabEntrance(paint, i);
                Squeeze squeeze(paint, kTab + i, area);
                Ripple(paint, kTab + i, area);
                const float lift = Hover(kTab + i) * (1.0f - coverage);
                if (lift > 0.01f) paint.Box({area.x + 1.6f, area.y + 4.0f, 2.0f, area.h - 8.0f}, 1.0f, Canvas::Fade(look.accent, lift));
                paint.Text({area.x + 7.0f + 2.5f * lift, area.y, area.w - 14.0f, area.h}, Pages::Label(name), 8.8f, Canvas::Mix(look.text, look.onAccent, coverage), Align::Left);
                Listen(0, kTab + i, area, [name] { OpenTop(name); });
            }
            if (perPage == kTabs) return;
            const float y = kListY + static_cast<float>(perPage) * kTabPitch;
            const float half = (kSideWidth - 3.0f) * 0.5f;
            const Rect up{kEdge, y, half, kTabHeight};
            const Rect down{kEdge + half + 3.0f, y, half, kTabHeight};
            {
                Squeeze squeeze(paint, kTabsLast, up);
                Gloss(paint, up, 6.0f, Lit(look.row, squeeze.amount));
                Ripple(paint, kTabsLast, up);
                paint.Chevron(up.MidX(), up.MidY() - 1.0f, 13.0f, Way::Up, look.text);
            }
            {
                Squeeze squeeze(paint, kTabsNext, down);
                Gloss(paint, down, 6.0f, Lit(look.row, squeeze.amount));
                Ripple(paint, kTabsNext, down);
                paint.Chevron(down.MidX(), down.MidY() + 1.0f, 13.0f, Way::Down, look.text);
            }
            Listen(0, kTabsLast, up, [] { TurnTabs(-1); }, "More categories");
            Listen(0, kTabsNext, down, [] { TurnTabs(1); }, "More categories");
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
                const float raw = (since - 0.026f * pace * static_cast<float>(order)) / (0.22f * pace);
                const float spring = OutBack(raw, 1.9f);
                slide = (1.0f - spring) * 11.0f * static_cast<float>(transitionWay);
                grow = 0.94f + 0.06f * spring;
                return Smooth(raw * 1.5f);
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
        };

        Switch Knob(const std::string& key, bool on) {
            auto found = switches.find(key);
            if (found == switches.end()) found = switches.emplace(key, std::pair{on, -10.0}).first;
            if (found->second.first != on) found->second = {on, now};
            const float p = Animated() ? std::clamp(static_cast<float>(now - found->second.second) / 0.28f, 0.0f, 1.0f) : 1.0f;
            const float colour = Smooth(p * 1.7f);
            const float move = OutBack(p, 1.5f);
            Switch result;
            result.amount = on ? colour : 1.0f - colour;
            result.travel = on ? move : 1.0f - move;
            result.swing = std::sin(p * kPi);
            return result;
        }

        void PaintSwatch(Painter& paint, float x, float y, int theme) {
            const Palette::Look sample = Palette::Of(theme);
            paint.Disc(x, y, 6.2f, look.dim);
            paint.Disc(x, y, 5.4f, sample.back);
            paint.Arc(x, y, 0.0f, 5.4f, -1.5708f, 1.5708f, sample.accent);
        }

        void PaintRow(Painter& paint, int slot, const Row& row, float base) {
            const Rect area{kListX, kListY + static_cast<float>(slot) * kRowPitch, kListWidth, kRowHeight};
            float slide = 0.0f;
            float rise = 0.0f;
            float grow = 1.0f;
            const float seen = Reveal(slot, slide, rise, grow);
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
            const float middle = area.MidY();
            float left = area.x + 9.0f;

            if (steps) {
                Gloss(paint, area, 6.0f, look.row);
                Setting* setting = row.setting;
                const Rect less{area.Right() - 116.0f, area.y + 2.2f, 20.0f, area.h - 4.4f};
                const Rect more{area.Right() - 22.2f, area.y + 2.2f, 20.0f, area.h - 4.4f};
                paint.Text({left, area.y, less.x - left - 5.0f, area.h}, label, 9.2f, look.text, Align::Left);
                const int ids[2] = {kLess + slot, kMore + slot};
                const Rect areas[2] = {less, more};
                for (int side = 0; side < 2; ++side) {
                    Squeeze squeeze(paint, ids[side], areas[side]);
                    Gloss(paint, areas[side], 5.0f, Lit(look.panel, squeeze.amount));
                    Ripple(paint, ids[side], areas[side]);
                    paint.Chevron(areas[side].MidX(), middle, 12.0f, side == 0 ? Way::Left : Way::Right, look.text);
                    const int direction = side == 0 ? -1 : 1;
                    Listen(0, ids[side], areas[side], [setting, direction] { setting->Step(direction); }, row.tooltip, true);
                }
                const std::string value = setting->Text();
                auto bump = bumps.find(label);
                if (bump == bumps.end()) bump = bumps.emplace(label, std::pair{value, -10.0}).first;
                else if (bump->second.first != value) bump->second = {value, now};
                const float since = Animated() ? static_cast<float>(now - bump->second.second) / 0.32f : 1.0f;
                const float pulse = since >= 0.0f && since < 1.0f ? std::sin(since * kPi) : 0.0f;
                const Rect text{less.Right() + 3.0f, area.y, more.x - less.Right() - 6.0f, area.h};
                Grow pop(paint, text, 1.0f + 0.22f * pulse);
                paint.Text(text, value, 9.2f, Canvas::Mix(look.accent, look.text, pulse * 0.75f));
                return;
            }

            const float lift = Hover(kRow + slot);
            const Switch knob = toggle ? Knob(label, row.active) : Switch{};
            Squeeze squeeze(paint, kRow + slot, area);
            Colour fill = Canvas::Mix(look.row, look.accent, 0.2f * knob.amount);
            if (plain) fill = Canvas::Fade(look.row, 0.5f);
            if (!plain && lift > 0.02f) paint.Glow(area, 6.0f, 3.0f, Canvas::Fade(look.accent, 0.22f * lift), 3);
            Gloss(paint, area, 6.0f, Lit(fill, squeeze.amount));
            if (knob.amount > 0.02f) paint.Frame(area, 6.0f, 1.0f, Canvas::Fade(look.accent, 0.4f * knob.amount));
            if (!plain) Ripple(paint, kRow + slot, area);
            if (knob.amount > 0.6f) Shine(paint, area, static_cast<float>(slot) * 0.43f);
            if (!plain && lift > 0.02f) paint.Box({area.x + 2.0f, area.y + 4.5f, 2.2f, area.h - 9.0f}, 1.1f, Canvas::Fade(look.accent, lift));
            left += 2.5f * lift;
            if (row.mod && row.mod->favourite.load()) {
                paint.Star(left + 4.0f, middle + 0.3f, 4.6f, true, look.accent);
                left += 13.0f;
            }
            float right = area.Right() - 8.0f;
            if (toggle) {
                const Rect track{right - 26.0f, middle - 6.4f, 26.0f, 12.8f};
                if (knob.amount > 0.02f) paint.Glow(track, 6.4f, 3.0f, Canvas::Fade(look.accent, 0.34f * knob.amount), 3);
                paint.Box(track, 6.4f, Canvas::Mix(Canvas::Mix(look.row, look.text, 0.28f), look.accent, knob.amount));
                const float reach = std::clamp(knob.travel, -0.12f, 1.12f);
                const float radius = 4.5f;
                const float stretch = 2.6f * knob.swing;
                const float squash = 1.0f - 0.1f * knob.swing;
                const float centre = Mix(track.x + 6.4f, track.Right() - 6.4f, reach);
                paint.Box({centre - radius - stretch * 0.5f, middle - radius * squash, radius * 2.0f + stretch, radius * 2.0f * squash}, radius * squash, Canvas::Mix(look.text, look.onAccent, knob.amount));
                right = track.x - 6.0f;
                const int theme = category == Pages::kThemes || category == kSearch ? Palette::Find(row.label) : -1;
                if (theme >= 0) {
                    PaintSwatch(paint, right - 6.0f, middle, theme);
                    right -= 18.0f;
                }
            } else if (link) {
                paint.Chevron(right - 4.0f + 3.0f * lift, middle, 11.0f, Way::Right, Canvas::Mix(look.dim, look.accent, lift));
                right -= 14.0f;
            } else if (row.ask) {
                const Rect chip{right - 22.0f, middle - 6.0f, 22.0f, 12.0f};
                paint.Box(chip, 4.0f, look.panel);
                paint.Text(chip, "Abc", 6.6f, look.dim);
                right = chip.x - 6.0f;
            }
            paint.Text({left, area.y, right - left, area.h}, label, 9.2f, plain ? look.dim : look.text, Align::Left);
            if (!plain) Listen(0, kRow + slot, area, [choice = row] { Choose(choice); }, row.tooltip, false, row.mod);
            else if (!row.tooltip.empty()) Listen(0, kRow + slot, area, [] {}, row.tooltip);
        }

        void PaintList(Painter& paint, float base) {
            for (int i = 0; i < kRows; ++i) {
                const std::size_t index = static_cast<std::size_t>(page * kRows + i);
                if (index >= rows.size()) break;
                PaintRow(paint, i, rows[index], base);
            }
            paint.alpha = base;
            paint.shiftX = 0.0f;
            paint.shiftY = 0.0f;
            if (!rows.empty()) return;
            const std::string empty = category != kSearch ? "Nothing here yet" : query.empty() ? "Type to search every mod and setting" : "Nothing matches \"" + query + "\"";
            paint.Text({kListX, kListY, kListWidth, kRows * kRowPitch}, empty, 9.5f, look.dim, Align::Centre, 3);
        }

        void PaintFooter(Painter& paint) {
            const int count = PageCount(rows.size(), kRows);
            const Rect last{kWidth - kEdge - 76.0f, kFooterY, 22.0f, kFooterHeight};
            const Rect next{kWidth - kEdge - 22.0f, kFooterY, 22.0f, kFooterHeight};
            const bool many = count > 1;
            const int ids[2] = {kPageLast, kPageNext};
            const Rect areas[2] = {last, next};
            for (int side = 0; side < 2; ++side) {
                Squeeze squeeze(paint, ids[side], areas[side]);
                Gloss(paint, areas[side], 6.0f, many ? Lit(look.row, squeeze.amount) : Canvas::Fade(look.row, 0.4f));
                if (many) Ripple(paint, ids[side], areas[side]);
                paint.Chevron(areas[side].MidX(), areas[side].MidY(), 12.0f, side == 0 ? Way::Left : Way::Right, many ? look.text : Canvas::Fade(look.dim, 0.6f));
                const int step = side == 0 ? -1 : 1;
                if (many) Listen(0, ids[side], areas[side], [step] { TurnPage(step); });
            }
            paint.Text({last.Right() + 2.0f, kFooterY, next.x - last.Right() - 4.0f, kFooterHeight}, std::to_string(page + 1) + " / " + std::to_string(count), 8.4f, look.dim);
            std::string line = now < hintUntil ? hint : "";
            if (line.empty() && Online::Outdated()) line = "Update available: open the Blooded.AC Launcher and press Update";
            paint.Text({kListX + 2.0f, kFooterY, last.x - kListX - 8.0f, kFooterHeight}, line, 7.6f, look.dim, Align::Left, 2);
        }

        void PaintMotes(Painter& paint, float width, float height, int salt) {
            if (!Ambient()) return;
            constexpr int kMotes = 9;
            for (int i = 0; i < kMotes; ++i) {
                const float speed = 0.03f + 0.04f * Seed(i, salt + 1);
                const float phase = Cycle(speed, Seed(i, salt + 2));
                const float sway = std::sin(Cycle(0.08f + 0.1f * Seed(i, salt + 3), Seed(i, salt + 4)) * 2.0f * kPi) * 7.0f;
                const float x = 12.0f + Seed(i, salt + 5) * (width - 24.0f) + sway;
                const float y = height - 5.0f - phase * (height - 10.0f);
                const float radius = 0.9f + Seed(i, salt + 6) * 1.6f;
                const float fade = std::sin(phase * kPi);
                paint.Arc(x, y, 0.0f, radius, 0.0f, kPi * 2.0f, Canvas::Fade(look.accent, 0.24f * fade * fade), 0.9f);
            }
        }

        void PaintShell(Painter& paint, float width, float height, int salt) {
            const Rect whole{0.0f, 0.0f, width, height};
            paint.Gradient(whole, 14.0f, Canvas::Mix(look.back, look.accent, 0.1f), Canvas::Mix(look.back, {0.0f, 0.0f, 0.0f, 1.0f}, Canvas::Brightness(look.back) > 0.5f ? 0.05f : 0.22f));
            PaintMotes(paint, width, height, salt);
            const float breath = Ambient() ? 0.5f + 0.1f * Wave(0.3) : 0.55f;
            paint.Frame(whole, 14.0f, 1.3f, Canvas::Fade(look.accent, breath));
            if (Ambient()) paint.Frame(whole.Inset(1.3f), 12.7f, 2.4f, Canvas::Fade(look.accent, 0.07f + 0.04f * Wave(0.3, 0.25)));
        }

        void PaintRule(Painter& paint) {
            const Rect rule{kEdge, kHeader - 1.0f, kWidth - kEdge * 2.0f, 0.8f};
            paint.Box(rule, 0.0f, Canvas::Fade(look.dim, 0.35f));
            if (!Ambient()) return;
            constexpr float kPeriod = 5.0f;
            constexpr float kSweep = 1.1f;
            const float t = static_cast<float>(std::fmod(now, static_cast<double>(kPeriod))) / kSweep;
            if (t < 0.0f || t >= 1.0f) return;
            const float centre = rule.x - 20.0f + (rule.w + 40.0f) * OutCubic(t);
            constexpr int kSlices = 14;
            constexpr float kSlice = 3.4f;
            for (int i = 0; i < kSlices; ++i) {
                const float u = (static_cast<float>(i) - (kSlices - 1) * 0.5f) / (kSlices * 0.5f);
                const float x0 = std::max(centre + (static_cast<float>(i) - kSlices * 0.5f) * kSlice, rule.x);
                const float x1 = std::min(centre + (static_cast<float>(i) + 1.0f - kSlices * 0.5f) * kSlice, rule.Right());
                if (x1 <= x0) continue;
                const float strength = (1.0f - std::abs(u)) * (1.0f - t * 0.5f) * 0.9f;
                paint.Box({x0, rule.y - 0.3f, x1 - x0, rule.h + 0.6f}, 0.0f, Canvas::Fade(look.accent, strength));
            }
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
            PaintHeader(paint);
            PaintTabs(paint);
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
            Key(paint, kShift, place(44.0f), caps == Caps::Locked ? "CAPS" : "Shift", caps != Caps::Off, [] { caps = caps == Caps::Off ? Caps::Once : caps == Caps::Once ? Caps::Locked : Caps::Off; });
            Key(paint, kSpace, place(132.0f), "Space", false, [] { PressKey(" "); });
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
            Key(paint, kCancel, place(50.0f), "Cancel", false, [] { TypingEnded(false); });
            Key(paint, kDone, place(50.0f), "Done", true, [] { TypingEnded(true); });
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
            tabGlide = {};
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
            return alive(anchor) && alive(boards[0]) && alive(boards[1]) && alive(pointers[0]) && alive(pointers[1]);
        }

        Vector3 BoardPlace(int board) {
            const float drop = board == 0 ? 0.0f : (kHeight + kKeysHeight) * 0.5f + kKeysGap;
            return {0.0f, 0.0f, -drop * kUnit};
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
                tabGlide.placed = false;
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
            for (int board = 0; board < 2 && !touching; ++board) {
                if (board == 1 && typing == Typing::None) break;
                const Scene::Matrix world = base * Scene::Matrix::From(BoardPlace(board), facing, {1, 1, 1});
                Vector3 local;
                if (!world.Inside(point, local)) continue;
                const float size = std::sqrt(world.x.x * world.x.x + world.x.y * world.x.y + world.x.z * world.x.z);
                const float tall = board == 0 ? kHeight : kKeysHeight;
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
                if (under && under->press && now - lastPress < 0.08) return;
                finger.armed = false;
                finger.held = -1;
                if (!under || !under->press) return;
                finger.held = under->id;
                finger.nextHold = now + 0.5;
                Fire(*under, pointer, false);
                return;
            }
            if (!under || under->id != finger.held) {
                finger.held = -1;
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
        gripHeld = buttons.menuGrip;
        ReadMenuButton(buttons.menu);
        if (phase == Phase::Closed && !wanted) {
            if (anchor && !Alive()) Discard();
            return;
        }
        Prepare();
        if (phase != Phase::Closed || wanted) Place(delta);
        for (int i = 0; i < 2; ++i) pointers[i]->SetLocal(PointerOffset(), {0, 0, 0, 1});
        pointers[1]->SetScale(0.01f);
        StepPhase();
        if (phase == Phase::Closed) return;
        look = Palette::Current();
        StepHover();
        for (auto& pointer : pointers) pointer->SetColour({look.accent[0], look.accent[1], look.accent[2]});
        pointers[1]->SetActive(floating);
        if (now >= nextRefresh) Refresh();
        widgets.clear();
        PaintBoard(shown);
        PaintKeys(shown);
        if (phase == Phase::Open) {
            Feel(0);
            if (floating) Feel(1);
        }
        boards[1]->SetActive(typing != Typing::None);
        for (int i = 0; i < 2; ++i) boards[i]->Draw(meshes[i]);
    }
}
