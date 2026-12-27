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
        std::map<std::string, std::pair<bool, double>> switches;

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
            return 1.0f - Smooth(static_cast<float>(now - found->second) / 0.2f);
        }

        struct Squeeze {
            Painter& paint;
            float amount;

            Squeeze(Painter& paint, int id, const Rect& area) : paint(paint), amount(Pressed(id)) {
                paint.zoom = 1.0f - 0.06f * amount;
                paint.zoomX = area.MidX();
                paint.zoomY = area.MidY();
            }

            ~Squeeze() { paint.zoom = 1.0f; }
        };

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
            Squeeze squeeze(paint, id, area);
            const Colour fill = chosen ? look.accent : Lit(look.row, squeeze.amount);
            paint.Box(area, 6.0f, usable ? fill : Canvas::Fade(fill, 0.4f));
            draw(usable ? (chosen ? look.onAccent : look.text) : Canvas::Fade(look.dim, 0.6f));
            if (usable) Listen(0, id, area, std::move(press), tip);
        }

        void PaintHeader(Painter& paint) {
            const std::string top = Pages::Top(category);
            const Rect back{kEdge, 7.0f, 24.0f, 22.0f};
            Icon(paint, kBack, back, false, CanReturn(), Return, "", [&](const Colour& ink) { paint.Chevron(back.MidX() - 1.0f, back.MidY(), 15.0f, Way::Left, ink); });

            const float textX = back.Right() + 7.0f;
            const std::string title = category == kSearch ? (query.empty() ? "Search" : "Search: " + query) : Pages::Label(category);
            paint.Text({textX, 5.0f, 112.0f, 9.0f}, Path(), 7.6f, look.dim, Align::Left);
            paint.Text({textX, 14.0f, 112.0f, 16.0f}, title, 13.5f, look.text, Align::Left);

            const bool update = Online::Outdated();
            const Rect chip{154.0f, 10.0f, 52.0f, 16.0f};
            paint.Box(chip, 8.0f, update ? look.accent : look.panel);
            const bool owner = Online::Role() == Online::kOwner;
            if (owner) paint.Crown(chip.x + 9.0f, chip.MidY(), 9.5f, {1.0f, 0.8f, 0.15f, 1.0f});
            paint.Text(owner ? Rect{chip.x + 16.0f, chip.y, chip.w - 19.0f, chip.h} : chip.Inset(3.0f), Version(), 7.6f, update ? look.onAccent : look.dim);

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
                 [&](const Colour& ink) { paint.Gear(gear.MidX(), gear.MidY(), 17.0f, ink, settings ? look.accent : look.row); });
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
            for (int i = 0; i < perPage; ++i) {
                const std::size_t index = static_cast<std::size_t>(tabPage * perPage + i);
                if (index >= tabs.size()) break;
                const std::string& name = tabs[index];
                const Rect area{kEdge, kListY + static_cast<float>(i) * kTabPitch, kSideWidth, kTabHeight};
                const bool chosen = name == top;
                Squeeze squeeze(paint, kTab + i, area);
                paint.Box(area, 6.0f, chosen ? look.accent : Lit(look.panel, squeeze.amount));
                paint.Text({area.x + 7.0f, area.y, area.w - 14.0f, area.h}, Pages::Label(name), 8.8f, chosen ? look.onAccent : look.text, Align::Left);
                Listen(0, kTab + i, area, [name] { OpenTop(name); });
            }
            if (perPage == kTabs) return;
            const float y = kListY + static_cast<float>(perPage) * kTabPitch;
            const float half = (kSideWidth - 3.0f) * 0.5f;
            const Rect up{kEdge, y, half, kTabHeight};
            const Rect down{kEdge + half + 3.0f, y, half, kTabHeight};
            {
                Squeeze squeeze(paint, kTabsLast, up);
                paint.Box(up, 6.0f, Lit(look.row, squeeze.amount));
                paint.Chevron(up.MidX(), up.MidY() - 1.0f, 13.0f, Way::Up, look.text);
            }
            {
                Squeeze squeeze(paint, kTabsNext, down);
                paint.Box(down, 6.0f, Lit(look.row, squeeze.amount));
                paint.Chevron(down.MidX(), down.MidY() + 1.0f, 13.0f, Way::Down, look.text);
            }
            Listen(0, kTabsLast, up, [] { TurnTabs(-1); }, "More categories");
            Listen(0, kTabsNext, down, [] { TurnTabs(1); }, "More categories");
        }

        float Reveal(int order, float& slide, float& rise) {
            slide = 0.0f;
            rise = 0.0f;
            const int kind = Animated() ? Options::transition.Int() : 3;
            if (kind == 3) return 1.0f;
            const float pace = Pace();
            const float since = static_cast<float>(now - transitionStart);
            if (kind == 0) {
                const float t = Smooth((since - 0.028f * pace * static_cast<float>(order)) / (0.16f * pace));
                slide = (1.0f - t) * 8.0f * static_cast<float>(transitionWay);
                return t;
            }
            const float t = Smooth(since / (0.18f * pace));
            if (kind == 1) rise = (1.0f - t) * 12.0f * static_cast<float>(transitionWay);
            return t;
        }

        float Knob(const std::string& key, bool on) {
            auto found = switches.find(key);
            if (found == switches.end()) found = switches.emplace(key, std::pair{on, -10.0}).first;
            if (found->second.first != on) found->second = {on, now};
            const float t = Animated() ? Smooth(static_cast<float>(now - found->second.second) / 0.13f) : 1.0f;
            return on ? t : 1.0f - t;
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
            const float seen = Reveal(slot, slide, rise);
            if (seen <= 0.0f) return;
            paint.alpha = base * seen;
            paint.shiftX = slide;
            paint.shiftY = rise;

            const bool steps = row.Steps();
            const bool toggle = !steps && !row.fixed;
            const bool link = !row.target.empty();
            const bool plain = !steps && !toggle && !link && !row.ask && !row.click;
            const std::string label = Clean(row);
            const float middle = area.MidY();
            float left = area.x + 9.0f;

            if (steps) {
                paint.Box(area, 6.0f, look.row);
                Setting* setting = row.setting;
                const Rect less{area.Right() - 116.0f, area.y + 2.2f, 20.0f, area.h - 4.4f};
                const Rect more{area.Right() - 22.2f, area.y + 2.2f, 20.0f, area.h - 4.4f};
                paint.Text({left, area.y, less.x - left - 5.0f, area.h}, label, 9.2f, look.text, Align::Left);
                const int ids[2] = {kLess + slot, kMore + slot};
                const Rect areas[2] = {less, more};
                for (int side = 0; side < 2; ++side) {
                    Squeeze squeeze(paint, ids[side], areas[side]);
                    paint.Box(areas[side], 5.0f, Lit(look.panel, squeeze.amount));
                    paint.Chevron(areas[side].MidX(), middle, 12.0f, side == 0 ? Way::Left : Way::Right, look.text);
                    const int direction = side == 0 ? -1 : 1;
                    Listen(0, ids[side], areas[side], [setting, direction] { setting->Step(direction); }, row.tooltip, true);
                }
                paint.Text({less.Right() + 3.0f, area.y, more.x - less.Right() - 6.0f, area.h}, setting->Text(), 9.2f, look.accent);
                return;
            }

            Squeeze squeeze(paint, kRow + slot, area);
            Colour fill = toggle && row.active ? Canvas::Mix(look.row, look.accent, 0.2f) : look.row;
            if (plain) fill = Canvas::Fade(look.row, 0.5f);
            paint.Box(area, 6.0f, Lit(fill, squeeze.amount));
            if (row.mod && row.mod->favourite.load()) {
                paint.Star(left + 4.0f, middle + 0.3f, 4.6f, true, look.accent);
                left += 13.0f;
            }
            float right = area.Right() - 8.0f;
            if (toggle) {
                const float amount = Knob(label, row.active);
                const Rect track{right - 26.0f, middle - 6.4f, 26.0f, 12.8f};
                paint.Box(track, 6.4f, Canvas::Mix(Canvas::Mix(look.row, look.text, 0.28f), look.accent, amount));
                paint.Disc(Mix(track.x + 6.4f, track.Right() - 6.4f, amount), middle, 4.5f, Canvas::Mix(look.text, look.onAccent, amount));
                right = track.x - 6.0f;
                const int theme = category == Pages::kThemes || category == kSearch ? Palette::Find(row.label) : -1;
                if (theme >= 0) {
                    PaintSwatch(paint, right - 6.0f, middle, theme);
                    right -= 18.0f;
                }
            } else if (link) {
                paint.Chevron(right - 4.0f, middle, 11.0f, Way::Right, look.dim);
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
                paint.Box(areas[side], 6.0f, many ? Lit(look.row, squeeze.amount) : Canvas::Fade(look.row, 0.4f));
                paint.Chevron(areas[side].MidX(), areas[side].MidY(), 12.0f, side == 0 ? Way::Left : Way::Right, many ? look.text : Canvas::Fade(look.dim, 0.6f));
                const int step = side == 0 ? -1 : 1;
                if (many) Listen(0, ids[side], areas[side], [step] { TurnPage(step); });
            }
            paint.Text({last.Right() + 2.0f, kFooterY, next.x - last.Right() - 4.0f, kFooterHeight}, std::to_string(page + 1) + " / " + std::to_string(count), 8.4f, look.dim);
            std::string line = now < hintUntil ? hint : "";
            if (line.empty() && Online::Outdated()) line = "Update available: open the Blooded.AC Launcher and press Update";
            paint.Text({kListX + 2.0f, kFooterY, last.x - kListX - 8.0f, kFooterHeight}, line, 7.6f, look.dim, Align::Left, 2);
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
            paint.Box({0.0f, 0.0f, kWidth, kHeight}, 14.0f, look.back);
            paint.Frame({0.0f, 0.0f, kWidth, kHeight}, 14.0f, 1.3f, Canvas::Fade(look.accent, 0.55f));
            paint.Box({kEdge, kHeader - 1.0f, kWidth - kEdge * 2.0f, 0.8f}, 0.0f, Canvas::Fade(look.dim, 0.35f));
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
            paint.Box(area, 5.0f, strong ? look.accent : Lit(look.row, squeeze.amount));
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
            paint.Box({0.0f, 0.0f, kWidth, kKeysHeight}, 14.0f, look.back);
            paint.Frame({0.0f, 0.0f, kWidth, kKeysHeight}, 14.0f, 1.3f, Canvas::Fade(look.accent, 0.55f));

            const Rect field{kEdge, 8.0f, kWidth - kEdge * 2.0f, 26.0f};
            paint.Box(field, 7.0f, look.panel);
            paint.Frame(field, 7.0f, 1.0f, look.accent);
            const std::string prompt = typing == Typing::Search ? "Search" : asking.title;
            const float promptWidth = std::min(paint.Width(prompt, 7.6f), 90.0f);
            paint.Text({field.x + 8.0f, field.y, promptWidth, field.h}, prompt, 7.6f, look.dim, Align::Left);
            const Rect line{field.x + 14.0f + promptWidth, field.y, field.w - 24.0f - promptWidth, field.h};
            const float size = paint.Text(line, typed, 12.0f, look.text, Align::Left);
            if (std::fmod(now, 1.0) < 0.55) {
                const float caret = std::min(line.x + paint.Width(typed, size) + 1.2f, line.Right());
                paint.Box({caret, field.y + 6.0f, 1.3f, field.h - 12.0f}, 0.0f, look.accent);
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
            constexpr float times[] = {0.2f, 0.17f, 0.14f, 0.0f};
            return times[std::clamp(Options::openAnimation.Int(), 0, 3)] * Pace();
        }

        void Shape(float amount, bool opening) {
            const int kind = Animated() ? std::clamp(Options::openAnimation.Int(), 0, 3) : 3;
            constexpr float kTiny = 0.0001f;
            Vector3 scale(1, 1, 1);
            shown = 1.0f;
            if (kind == 0) {
                const float size = opening && amount < 1.0f ? amount * (1.0f + 0.35f * (1.0f - amount)) : amount;
                scale = {std::max(size, kTiny), std::max(size, kTiny), 1.0f};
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
                Sound::MenuOpened();
                Begin(Phase::Opening);
            } else if (phase == Phase::Open && !wanted) {
                Sound::MenuClosed();
                Begin(Phase::Closing);
            }
            if (phase == Phase::Closed) return;
            if (phase == Phase::Open) {
                Shape(1.0f, true);
                return;
            }
            const float duration = OpenTime();
            const float t = duration <= 0.0f ? 1.0f : std::min(static_cast<float>(now - phaseStart) / duration, 1.0f);
            const bool opening = phase == Phase::Opening;
            Shape(opening ? Smooth(t) : 1.0f - Smooth(t), opening);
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
                if (!through && (depth > kTouch || depth < -kBehind)) {
                    if (depth > kRelease || depth < -kBehind) finger.armed = true;
                    continue;
                }
                touching = true;
                for (Widget& widget : widgets) {
                    if (widget.board == board && widget.area.Has(x, y)) under = &widget;
                }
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
