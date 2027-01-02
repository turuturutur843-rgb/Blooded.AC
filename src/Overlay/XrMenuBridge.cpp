#include "XrMenuBridge.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <iterator>
#include <vector>

#include <imgui.h>

#include "ConsoleDesign.hpp"
#include "XrOverlay.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "MenuState.hpp"
#include "Pages.hpp"
#include "XRInput.hpp"

using namespace BloodedVR;

namespace {
    constexpr float kMenuHeight = 850.0f;
    constexpr float kKeyboardHeight = 330.0f;
    constexpr float kPi = 3.14159265f;

    enum class Typing { None, Search, Name };

    using Pages::Row;

    struct Look {
        ImVec4 main;
        ImVec4 second;
        ImVec4 accent;
        ImVec4 text;
    };

    Look look;
    std::string current = Pages::kMain;
    std::string aside;
    std::string asideFrom;
    int listPage = 0;
    double pageOpened = 0.0;
    double menuOpened = 0.0;
    bool wasVisible = false;
    float animationAlpha = 1.0f;
    std::string search;
    std::string nameDraft;
    Pages::Ask asking;
    Typing typing = Typing::None;
    ImGuiID pressedId = 0;
    double pressedAt = -10.0;
    std::string hoveredTip;

    ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
    }

    ImVec4 Alpha(ImVec4 colour, float alpha) {
        colour.w *= alpha;
        return colour;
    }

    float Luminance(const ImVec4& c) { return c.x * 0.299f + c.y * 0.587f + c.z * 0.114f; }

    ImVec4 Readable(const ImVec4& on) {
        return Luminance(on) > 0.55f ? ImVec4(0.05f, 0.05f, 0.05f, 1.0f) : ImVec4(0.97f, 0.96f, 1.0f, 1.0f);
    }

    void UpdateLook() {
        if (Options::customColours.On()) {
            look.main = {Options::mainRed.Float(), Options::mainGreen.Float(), Options::mainBlue.Float(), 1.0f};
            look.second = {Options::secondRed.Float(), Options::secondGreen.Float(), Options::secondBlue.Float(), 1.0f};
        } else {
            const auto& theme = Data::themes[Options::theme.Int()];
            look.main = {theme.main[0], theme.main[1], theme.main[2], 1.0f};
            look.second = {theme.secondary[0], theme.secondary[1], theme.secondary[2], 1.0f};
        }
        if (Options::rainbow.On()) {
            const float hue = static_cast<float>(std::fmod(Runtime::Now() * Options::rainbowSpeed.Float(), 1.0));
            ImGui::ColorConvertHSVtoRGB(hue, 0.75f, 0.9f, look.main.x, look.main.y, look.main.z);
        }
        const bool close = std::fabs(Luminance(look.main) - Luminance(look.second)) < 0.12f;
        look.accent = close ? Mix(look.main, Luminance(look.main) > 0.5f ? ImVec4(0, 0, 0, 1) : ImVec4(1, 1, 1, 1), 0.35f) : look.main;
        look.text = Readable(look.second);

        ImGuiStyle& style = ImGui::GetStyle();
        const float round = Options::rounding.Float();
        style.WindowRounding = round;
        style.ChildRounding = round;
        style.FrameRounding = round * 0.6f;
        style.PopupRounding = round * 0.6f;
        style.GrabRounding = round * 0.5f;
        style.TabRounding = round * 0.5f;
        style.ScrollbarRounding = round;
        style.WindowBorderSize = Options::border.Float();
        style.FontSizeBase = 28.0f;
        style.FontScaleMain = Options::fontScale.Float();
        style.Alpha = std::clamp(animationAlpha, 0.0f, 1.0f);

        ImVec4* c = style.Colors;
        c[ImGuiCol_Text] = look.text;
        c[ImGuiCol_TextDisabled] = Alpha(look.text, 0.6f);
        c[ImGuiCol_WindowBg] = Alpha(look.second, Options::opacity.Float());
        c[ImGuiCol_PopupBg] = Alpha(look.second, 0.98f);
        c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_Border] = Alpha(look.accent, 0.8f);
        c[ImGuiCol_Button] = Alpha(look.accent, 0.45f);
        c[ImGuiCol_ButtonHovered] = Alpha(look.accent, 0.7f);
        c[ImGuiCol_ButtonActive] = look.accent;
        c[ImGuiCol_FrameBg] = Alpha(look.accent, 0.35f);
        c[ImGuiCol_FrameBgHovered] = Alpha(look.accent, 0.55f);
        c[ImGuiCol_FrameBgActive] = Alpha(look.accent, 0.75f);
        c[ImGuiCol_Header] = Alpha(look.accent, 0.45f);
        c[ImGuiCol_HeaderHovered] = Alpha(look.accent, 0.65f);
        c[ImGuiCol_HeaderActive] = look.accent;
        c[ImGuiCol_Tab] = Alpha(look.accent, 0.3f);
        c[ImGuiCol_TabHovered] = Alpha(look.accent, 0.8f);
        c[ImGuiCol_TabSelected] = Alpha(look.accent, 0.7f);
        c[ImGuiCol_CheckMark] = ImVec4(1.0f, 0.22f, 0.32f, 1.0f);
        c[ImGuiCol_SliderGrab] = Mix(look.accent, ImVec4(1, 1, 1, 1), 0.35f);
        c[ImGuiCol_SliderGrabActive] = ImVec4(1.0f, 0.72f, 0.76f, 1.0f);
        c[ImGuiCol_Separator] = Alpha(look.accent, 0.6f);
        c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab] = Alpha(look.accent, 0.7f);
    }

    void Feedback(ImGuiID id) {
        pressedId = id;
        pressedAt = ImGui::GetTime();
        const float strength = Options::haptics.Float();
        if (strength <= 0.0f) return;
        const Controller hand = MenuState::rightHanded.load() ? Controller::CLeft : Controller::CRight;
        Runtime::Post([hand, strength] { XRInput::SendHapticImpulse(hand, strength, 0.05f); });
    }

    void Open(const std::string& category) {
        if (category == aside && Pages::Parent(category) == current) aside.clear();
        current = category;
        listPage = 0;
        pageOpened = ImGui::GetTime();
        Pages::Remember(category);
    }

    void AskName(const Pages::Ask& ask) {
        asking = ask;
        nameDraft = ask.text;
        typing = Typing::Name;
    }

    void OpenAside(const std::string& category) {
        aside = category;
        asideFrom = current;
        Open(category);
    }

    std::string Back() { return current == aside ? asideFrom : Pages::Parent(current); }

    void Prepare(std::vector<Row>& rows) {
        for (Row& row : rows) {
            if (row.aside) row.click = [target = row.target] { OpenAside(target); };
            else if (!row.target.empty()) row.click = [target = row.target] { Open(target); };
            else if (row.ask) row.click = [ask = *row.ask] { AskName(ask); };
        }
    }

    std::vector<Row> CurrentRows() {
        std::vector<Row> rows = search.empty() ? Pages::Rows(current) : Pages::Search(search);
        if (search.empty() && Back() != Pages::kMain) {
            Row back;
            back.label = "< " + Pages::Label(Back());
            back.target = Back();
            rows.insert(rows.begin(), std::move(back));
        }
        Prepare(rows);
        return rows;
    }

    std::string PageTitle() {
        if (!search.empty()) return "Search: " + search;
        return current == Pages::kMain ? "Home" : Pages::Label(current);
    }

    std::string Tab() { return Pages::Top(current); }

    std::string Title() { return Config::MenuName(); }

    void DrawTitle(ImDrawList* draw, ImVec2 centre, float size, float maxWidth) {
        const std::string title = Title();
        ImFont* font = ImGui::GetFont();
        const float natural = font->CalcTextSizeA(size, FLT_MAX, 0.0f, title.c_str()).x;
        if (natural > maxWidth) size *= maxWidth / natural;
        const ImVec2 full = font->CalcTextSizeA(size, FLT_MAX, 0.0f, title.c_str());
        draw->AddText(font, size, ImVec2(centre.x - full.x * 0.5f, centre.y - full.y * 0.5f), ImGui::GetColorU32(look.text), title.c_str());
    }

    void ShadowText(ImDrawList* draw, ImVec2 low, ImVec2 high, const std::string& text, ImVec4 colour, bool centred) {
        ImFont* font = ImGui::GetFont();
        float size = ImGui::GetFontSize();
        const float room = std::max(high.x - low.x, 1.0f);
        const float width = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
        if (width > room) size *= std::max(room / width, 0.55f);
        const ImVec2 area = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
        const float x = centred ? low.x + std::max((room - area.x) * 0.5f, 0.0f) : low.x;
        draw->PushClipRect(low, high, true);
        draw->AddText(font, size, ImVec2(x, (low.y + high.y - area.y) * 0.5f), ImGui::GetColorU32(colour), text.c_str());
        draw->PopClipRect();
    }

    float PressScale(ImGuiID id) {
        const float t = static_cast<float>(ImGui::GetTime() - pressedAt) / 0.2f;
        if (!Options::animateButtons.On() || id != pressedId || t >= 1.0f) return 1.0f;
        return 1.0f - 0.06f * std::sin(t * kPi);
    }

    struct Entrance {
        float alpha = 1.0f;
        float scale = 1.0f;
        float slide = 0.0f;
        bool visible = true;
    };

    Entrance Enter(int index) {
        Entrance result;
        const int style = Options::animateButtons.On() ? Options::transition.Int() : 3;
        if (style == 3) return result;
        constexpr float durations[] = {0.26f, 0.16f, 0.09f};
        constexpr float staggers[] = {0.05f, 0.028f, 0.015f};
        const int speed = Options::transitionSpeed.Int();
        const float elapsed = static_cast<float>(ImGui::GetTime() - pageOpened) - (style == 0 ? index * staggers[speed] : 0.0f);
        const float t = std::clamp(elapsed / durations[speed], 0.0f, 1.0f);
        const float ease = t * t * (3.0f - 2.0f * t);
        result.visible = t > 0.0f;
        result.alpha = ease;
        if (style == 0) result.slide = (1.0f - ease) * 30.0f;
        if (style == 1) result.slide = (1.0f - ease) * 90.0f;
        return result;
    }

    bool Hit(const char* id, ImVec2 low, ImVec2 high, bool repeat, bool& hovered) {
        ImGui::SetCursorScreenPos(low);
        ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, repeat);
        const bool pressed = ImGui::InvisibleButton(id, ImVec2(std::max(high.x - low.x, 1.0f), std::max(high.y - low.y, 1.0f)));
        ImGui::PopItemFlag();
        hovered = ImGui::IsItemHovered();
        if (pressed) Feedback(ImGui::GetItemID());
        return pressed;
    }

    bool DrawButton(const char* id, ImVec2 low, ImVec2 high, const std::string& label, bool active, float alpha, bool repeat) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        bool hovered = false;
        const bool pressed = Hit(id, low, high, repeat, hovered);
        const float scale = PressScale(ImGui::GetItemID());
        const ImVec2 centre((low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f);
        const ImVec2 half((high.x - low.x) * 0.5f * scale, (high.y - low.y) * 0.5f * scale);
        const ImVec2 a(centre.x - half.x, centre.y - half.y);
        const ImVec2 b(centre.x + half.x, centre.y + half.y);
        ImVec4 fill = active ? look.accent : Mix(look.second, look.accent, hovered ? 0.48f : 0.24f);
        fill.w = active ? 1.0f : 0.92f;
        const float round = std::min(Options::rounding.Float() * 0.7f, half.y);
        const ImVec4 upper = Mix(fill, ImVec4(1.0f, 0.36f, 0.43f, 1.0f), active ? 0.24f : 0.08f);
        const ImVec4 lower = Mix(fill, ImVec4(0.025f, 0.004f, 0.012f, 1.0f), active ? 0.34f : 0.18f);
        draw->AddRectFilledMultiColor(a, b, ImGui::GetColorU32(Alpha(upper, alpha)), ImGui::GetColorU32(Alpha(upper, alpha)),
                                      ImGui::GetColorU32(Alpha(lower, alpha)), ImGui::GetColorU32(Alpha(lower, alpha)));
        draw->AddRect(a, b, ImGui::GetColorU32(Alpha(active ? ImVec4(1.0f, 0.48f, 0.54f, 0.85f) : look.accent, (hovered ? 0.9f : 0.38f) * alpha)), round, 0, hovered || active ? 2.0f : 1.0f);
        ShadowText(draw, ImVec2(a.x + 14.0f, a.y), ImVec2(b.x - 14.0f, b.y), label, Alpha(Readable(fill), alpha), true);
        return pressed;
    }

    void DrawStar(ImVec2 centre, float radius, bool filled, float alpha) {
        ImVec2 points[10];
        for (int i = 0; i < 10; ++i) {
            const float angle = -kPi * 0.5f + i * kPi / 5.0f;
            const float r = i % 2 == 0 ? radius : radius * 0.45f;
            points[i] = ImVec2(centre.x + std::cos(angle) * r, centre.y + std::sin(angle) * r);
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        if (filled) draw->AddConcavePolyFilled(points, 10, ImGui::GetColorU32(ImVec4(1.0f, 0.8f, 0.2f, alpha)));
        else draw->AddPolyline(points, 10, ImGui::GetColorU32(Alpha(look.text, 0.6f * alpha)), ImDrawFlags_Closed, 2.0f);
    }

    void ToggleFavourite(Mod& mod) {
        mod.favourite = !mod.favourite.load();
        Config::MarkDirty();
    }

    void DrawRow(Row& row, int index, ImVec2 low, ImVec2 high) {
        const Entrance entrance = Enter(index);
        if (!entrance.visible) return;
        const ImVec2 centre((low.x + high.x) * 0.5f + entrance.slide, (low.y + high.y) * 0.5f);
        const ImVec2 half((high.x - low.x) * 0.5f * entrance.scale, (high.y - low.y) * 0.5f * entrance.scale);
        const ImVec2 a(centre.x - half.x, centre.y - half.y);
        const ImVec2 b(centre.x + half.x, centre.y + half.y);
        const float height = b.y - a.y;
        ImGui::PushID(index);
        if (row.Steps()) {
            const bool repeat = Options::holdRepeat.On();
            if (DrawButton("-", a, ImVec2(a.x + height, b.y), "-", false, entrance.alpha, repeat)) row.setting->Step(-1);
            if (DrawButton("+", ImVec2(b.x - height, a.y), b, "+", false, entrance.alpha, repeat)) row.setting->Step(1);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 inner(a.x + height + 6.0f, a.y);
            const ImVec2 outer(b.x - height - 6.0f, b.y);
            draw->AddRectFilled(inner, outer, ImGui::GetColorU32(Alpha(Mix(look.second, look.accent, 0.2f), 0.85f * entrance.alpha)), std::min(Options::rounding.Float() * 0.7f, height * 0.5f));
            ShadowText(draw, ImVec2(inner.x + 8.0f, inner.y), ImVec2(outer.x - 8.0f, outer.y), row.label + ": " + row.setting->Text(), Alpha(look.text, entrance.alpha), true);
        } else {
            const float side = row.mod ? height + 6.0f : 0.0f;
            if (DrawButton("row", a, ImVec2(b.x - side, b.y), row.label, row.active, entrance.alpha, false) && row.click) row.click();
            if (ImGui::IsItemHovered() && !row.tooltip.empty()) hoveredTip = row.tooltip;
            if (row.mod) {
                bool hovered = false;
                const ImVec2 corner(b.x - height, a.y);
                if (Hit("star", corner, b, false, hovered)) ToggleFavourite(*row.mod);
                DrawStar(ImVec2(corner.x + height * 0.5f, centre.y), height * (hovered ? 0.36f : 0.3f), row.mod->favourite.load(), entrance.alpha);
            }
        }
        ImGui::PopID();
    }

    void OpenSearch() {
        typing = typing == Typing::Search ? Typing::None : Typing::Search;
    }

    void DrawTip(ImVec2 low, ImVec2 high) {
        std::string text;
        if (typing == Typing::Name) text = asking.title + ": " + nameDraft + "_";
        else if (typing == Typing::Search) text = "Search: " + search + "_";
        else if (Options::tooltips.On()) text = hoveredTip;
        if (text.empty() && Options::showFps.On()) {
            char fps[24];
            std::snprintf(fps, sizeof fps, "%.0f FPS", ImGui::GetIO().Framerate);
            text = fps;
        }
        if (!text.empty()) ShadowText(ImGui::GetWindowDrawList(), low, high, text, Alpha(look.text, 0.8f), true);
    }

    constexpr ImGuiWindowFlags kPanelFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;

    void BeginPanel(float width, float screenWidth) {
        ImGui::SetNextWindowPos(ImVec2((screenWidth - width) * 0.5f, 10.0f));
        ImGui::SetNextWindowSize(ImVec2(width, kMenuHeight - 20.0f));
        ImGui::Begin("Blooded.AC", nullptr, kPanelFlags);
        const ImVec2 low = ImGui::GetWindowPos();
        const ImVec2 high(low.x + ImGui::GetWindowWidth(), low.y + ImGui::GetWindowHeight());
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec4 top = Mix(look.second, ImVec4(0.30f, 0.012f, 0.045f, 1.0f), 0.48f);
        const ImVec4 bottom = Mix(look.second, ImVec4(0.012f, 0.003f, 0.009f, 1.0f), 0.38f);
        draw->AddRectFilled(low, high, ImGui::GetColorU32(bottom), Options::rounding.Float());
        const float inset = std::max(Options::rounding.Float(), 8.0f);
        draw->AddRectFilledMultiColor(ImVec2(low.x + inset, low.y + inset), ImVec2(high.x - inset, high.y - inset),
                                      ImGui::GetColorU32(Alpha(top, Options::opacity.Float())), ImGui::GetColorU32(Alpha(top, Options::opacity.Float())),
                                      ImGui::GetColorU32(Alpha(bottom, Options::opacity.Float())), ImGui::GetColorU32(Alpha(bottom, Options::opacity.Float())));
        const float pulse = 0.72f + 0.18f * std::sin(static_cast<float>(ImGui::GetTime()) * 2.4f);
        draw->AddRect(ImVec2(low.x + 1.0f, low.y + 1.0f), ImVec2(high.x - 1.0f, high.y - 1.0f),
                      ImGui::GetColorU32(Alpha(look.accent, pulse)), Options::rounding.Float(), 0, 2.2f);
        draw->AddRectFilledMultiColor(ImVec2(low.x + 18.0f, low.y + 3.0f), ImVec2(high.x - 18.0f, low.y + 8.0f),
                                      ImGui::GetColorU32(ImVec4(1.0f, 0.16f, 0.25f, 0.95f)),
                                      ImGui::GetColorU32(ImVec4(1.0f, 0.42f, 0.48f, 0.75f)),
                                      ImGui::GetColorU32(ImVec4(0.48f, 0.012f, 0.07f, 0.12f)),
                                      ImGui::GetColorU32(ImVec4(0.48f, 0.012f, 0.07f, 0.12f)));
    }

    void DrawWidget(Row& row, int index) {
        ImGui::PushID(index);
        if (row.Steps()) {
            Setting& setting = *row.setting;
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
            if (setting.kind == SettingKind::Choice) {
                if (ImGui::BeginCombo(row.label.c_str(), setting.Text().c_str())) {
                    for (int i = 0; i < static_cast<int>(setting.options.size()); ++i) {
                        ImGui::PushID(i);
                        if (ImGui::Selectable(setting.options[i].c_str(), i == setting.Int())) {
                            setting.Set(static_cast<float>(i));
                            Feedback(ImGui::GetItemID());
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
            } else {
                float value = setting.Float();
                const char* format = setting.kind == SettingKind::Integer ? "%.0f" : setting.step < 0.01f ? "%.3f" : "%.2f";
                if (ImGui::SliderFloat(row.label.c_str(), &value, setting.minimum, setting.maximum, format)) setting.Set(value);
            }
        } else if (!row.fixed) {
            bool value = row.active;
            if (ImGui::Checkbox(row.label.c_str(), &value)) {
                Feedback(ImGui::GetItemID());
                row.click();
            }
        } else if (ImGui::Button(row.label.c_str(), ImVec2(ImGui::GetContentRegionAvail().x - 60.0f, 0.0f)) && row.click) {
            Feedback(ImGui::GetItemID());
            row.click();
        }
        if (ImGui::IsItemHovered() && !row.tooltip.empty()) hoveredTip = row.tooltip;
        if (row.mod) {
            const float height = ImGui::GetFrameHeight();
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - height);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("star", ImVec2(height, height))) ToggleFavourite(*row.mod);
            DrawStar(ImVec2(at.x + height * 0.5f, at.y + height * 0.5f), height * 0.35f, row.mod->favourite.load(), 1.0f);
        }
        ImGui::PopID();
    }

    void DrawHeader() {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        DrawTitle(ImGui::GetWindowDrawList(), ImVec2(at.x + width * 0.5f, at.y + 26.0f), 42.0f, width - 340.0f);
        if (DrawButton("find", ImVec2(at.x + width - 150.0f, at.y), ImVec2(at.x + width, at.y + 52.0f), "Search", typing == Typing::Search, 1.0f, false)) OpenSearch();
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + 60.0f));
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
        ImGui::Separator();
    }

    void DrawFooter() {
        const ImVec2 origin = ImGui::GetWindowPos();
        const float bottom = origin.y + ImGui::GetWindowHeight() - 10.0f;
        DrawTip(ImVec2(origin.x + 20.0f, bottom - 40.0f), ImVec2(origin.x + ImGui::GetWindowWidth() - 20.0f, bottom));
    }

    void DrawTabsLayout(float width) {
        BeginPanel(1160.0f, width);
        DrawHeader();
        const std::vector<std::string> pages = Pages::Categories();
        const auto body = [&] {
            ImGui::BeginChild("list", ImVec2(0.0f, -46.0f));
            std::vector<Row> rows = CurrentRows();
            for (int i = 0; i < static_cast<int>(rows.size()); ++i) DrawWidget(rows[i], i);
            if (rows.empty()) ImGui::TextDisabled("Nothing here yet");
            ImGui::EndChild();
        };
        if (!search.empty()) {
            body();
        } else if (ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
            static std::string selected;
            const std::string tab = Tab();
            const std::string wanted = tab == Pages::kMain ? pages.front() : tab;
            for (const std::string& page : pages) {
                const bool force = selected != wanted && page == wanted;
                if (!ImGui::BeginTabItem(page.c_str(), nullptr, force ? ImGuiTabItemFlags_SetSelected : 0)) continue;
                if (selected == wanted && page != tab) {
                    Open(page);
                    selected = page;
                } else if (page == wanted) {
                    selected = wanted;
                    if (tab != wanted) Open(wanted);
                }
                body();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        DrawFooter();
        ImGui::End();
    }

    void DrawSidebarLayout(float width) {
        BeginPanel(1160.0f, width);
        DrawHeader();
        const std::vector<std::string> pages = Pages::Categories();
        if (current == Pages::kMain) Open(pages.front());
        ImGui::BeginChild("side", ImVec2(330.0f, -46.0f));
        for (int i = 0; i < static_cast<int>(pages.size()); ++i) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (DrawButton("side", at, ImVec2(at.x + ImGui::GetContentRegionAvail().x, at.y + 50.0f), pages[i], search.empty() && pages[i] == Tab(), 1.0f, false)) {
                search.clear();
                Open(pages[i]);
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("rows", ImVec2(0.0f, -46.0f));
        std::vector<Row> rows = CurrentRows();
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float rowWidth = ImGui::GetContentRegionAvail().x;
            DrawRow(rows[i], std::min(i, 12), at, ImVec2(at.x + rowWidth, at.y + 58.0f));
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy(ImVec2(rowWidth, 58.0f));
        }
        if (rows.empty()) ImGui::TextDisabled("Nothing here yet");
        ImGui::EndChild();
        DrawFooter();
        ImGui::End();
    }

    void Type(char key) {
        std::string& target = typing == Typing::Name ? nameDraft : search;
        if (target.size() < 32) target += key;
        if (typing == Typing::Search) listPage = 0;
    }

    void DrawKeyboard(float width) {
        ImGui::SetNextWindowPos(ImVec2(0.0f, kMenuHeight));
        ImGui::SetNextWindowSize(ImVec2(width, kKeyboardHeight));
        ImGui::Begin("Keyboard", nullptr, kPanelFlags);
        const ImVec2 origin = ImGui::GetWindowPos();
        static bool upper = false;
        const char* lines[] = {"1234567890", "qwertyuiop", "asdfghjkl.", "zxcvbnm-_!"};
        const float pitchX = (width - 240.0f) / 10.0f;
        const float pitchY = (kKeyboardHeight - 24.0f) / 5.0f;
        for (int line = 0; line < 4; ++line) {
            for (int i = 0; i < 10; ++i) {
                char key = lines[line][i];
                if (upper) key = static_cast<char>(std::toupper(static_cast<unsigned char>(key)));
                const ImVec2 low(origin.x + 14.0f + i * pitchX, origin.y + 12.0f + line * pitchY);
                const std::string label(1, key);
                ImGui::PushID(line * 10 + i);
                if (DrawButton("key", low, ImVec2(low.x + pitchX - 6.0f, low.y + pitchY - 6.0f), label, false, 1.0f, false)) Type(key);
                ImGui::PopID();
            }
        }
        const float spaceTop = origin.y + 12.0f + 4.0f * pitchY;
        if (DrawButton("Space", ImVec2(origin.x + 14.0f, spaceTop), ImVec2(origin.x + 8.0f + 10.0f * pitchX, spaceTop + pitchY - 6.0f), "Space", false, 1.0f, false)) Type(' ');
        const float side = origin.x + 20.0f + 10.0f * pitchX;
        const float edge = origin.x + width - 14.0f;
        const float tall = (kKeyboardHeight - 24.0f) / 4.0f;
        const auto special = [&](int slot, const char* label, bool active, bool repeat) {
            const float y = origin.y + 12.0f + slot * tall;
            return DrawButton(label, ImVec2(side, y), ImVec2(edge, y + tall - 6.0f), label, active, 1.0f, repeat);
        };
        std::string& target = typing == Typing::Name ? nameDraft : search;
        if (special(0, "Delete", false, true) && !target.empty()) target.pop_back();
        if (special(1, "Shift", upper, false)) upper = !upper;
        if (special(2, "Clear", false, false)) target.clear();
        if (special(3, "Done", false, false)) {
            if (typing == Typing::Name) asking.done(nameDraft);
            typing = Typing::None;
        }
        ImGui::End();
    }

    void DrawToasts(float width) {
        const auto toasts = Runtime::Toasts();
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        const double now = Runtime::Now();
        const float life = Options::notificationTime.Float();
        float y = kMenuHeight - 20.0f;
        for (auto toast = toasts.rbegin(); toast != toasts.rend(); ++toast) {
            const float age = static_cast<float>(now - toast->created);
            const float alpha = std::clamp(std::min(age / 0.15f, (life - age) / 0.3f), 0.0f, 1.0f);
            const std::string text = toast->title + ": " + toast->message;
            const ImVec2 size = ImGui::CalcTextSize(text.c_str());
            const float x = (width - size.x) * 0.5f;
            const float top = y - size.y - 20.0f;
            draw->AddRectFilled(ImVec2(x - 18.0f, top), ImVec2(x + size.x + 18.0f, y), ImGui::GetColorU32(Alpha(look.second, 0.92f * alpha)), 10.0f);
            draw->AddRect(ImVec2(x - 18.0f, top), ImVec2(x + size.x + 18.0f, y), ImGui::GetColorU32(Alpha(look.accent, alpha)), 10.0f, 0, 2.0f);
            draw->AddText(ImVec2(x, top + 10.0f), ImGui::GetColorU32(Alpha(look.text, alpha)), text.c_str());
            y = top - 8.0f;
        }
    }

    void DrawArrayList(float width) {
        if (!Options::arrayList.On() || MenuState::boardOpen.load()) return;
        std::vector<std::pair<float, const std::string*>> names;
        for (const auto& mod : Registry::Mods()) {
            if (mod->enabled.load()) names.push_back({ImGui::CalcTextSize(mod->name.c_str()).x, &mod->name});
        }
        std::sort(names.begin(), names.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        float y = 60.0f;
        for (const auto& [length, name] : names) {
            const float height = ImGui::GetFontSize() + 8.0f;
            const float x = width - 60.0f - length;
            draw->AddRectFilled(ImVec2(x - 10.0f, y), ImVec2(width - 50.0f, y + height), ImGui::GetColorU32(Alpha(look.second, 0.7f)));
            draw->AddRectFilled(ImVec2(width - 50.0f, y), ImVec2(width - 45.0f, y + height), ImGui::GetColorU32(look.accent));
            draw->AddText(ImVec2(x, y + 4.0f), ImGui::GetColorU32(look.text), name->c_str());
            y += height;
            if (y > kMenuHeight - 200.0f) break;
        }
    }

    // ---- Console design -------------------------------------------------
    namespace Console {
        using ConsoleDesign::Rgba;

        ImVec4 V(const Rgba& c, float alpha = 1.0f) { return ImVec4(c.r, c.g, c.b, c.a * alpha); }
        ImU32 Col(const Rgba& c, float alpha = 1.0f) { return ImGui::GetColorU32(V(c, alpha)); }

        enum class Icon { Home, Music, Grid, Star, Brush, Flask, List, Gear, Heart };

        struct RailItem {
            Icon icon;
            const char* page;  // page opened by this icon
        };

        // Rail order follows the mock-up. Pages that do not exist are greyed out.
        const RailItem kRail[] = {
                {Icon::Home, ""},          {Icon::Music, "Sound Board"},   {Icon::Grid, "Enabled Mods"},
                {Icon::Star, "Favorite Mods"}, {Icon::Brush, "Themes"},    {Icon::Flask, "Experimental"},
                {Icon::List, "Mod Settings"},  {Icon::Gear, "Settings"},   {Icon::Heart, "Credits"},
        };

        void DrawIcon(ImDrawList* d, Icon icon, ImVec2 c, float s, ImU32 col) {
            switch (icon) {
                case Icon::Home:
                    d->AddTriangleFilled(ImVec2(c.x - s, c.y - 0.05f * s), ImVec2(c.x, c.y - s), ImVec2(c.x + s, c.y - 0.05f * s), col);
                    d->AddRectFilled(ImVec2(c.x - 0.68f * s, c.y - 0.05f * s), ImVec2(c.x + 0.68f * s, c.y + 0.85f * s), col, 2.0f);
                    break;
                case Icon::Music:
                    d->AddCircleFilled(ImVec2(c.x - 0.45f * s, c.y + 0.6f * s), 0.34f * s, col);
                    d->AddCircleFilled(ImVec2(c.x + 0.6f * s, c.y + 0.4f * s), 0.34f * s, col);
                    d->AddLine(ImVec2(c.x - 0.2f * s, c.y + 0.55f * s), ImVec2(c.x - 0.2f * s, c.y - 0.85f * s), col, 0.2f * s);
                    d->AddLine(ImVec2(c.x + 0.85f * s, c.y + 0.35f * s), ImVec2(c.x + 0.85f * s, c.y - 1.0f * s), col, 0.2f * s);
                    d->AddLine(ImVec2(c.x - 0.2f * s, c.y - 0.8f * s), ImVec2(c.x + 0.85f * s, c.y - 0.95f * s), col, 0.3f * s);
                    break;
                case Icon::Grid: {
                    const float g = 0.08f * s;
                    d->AddRectFilled(ImVec2(c.x - s, c.y - s), ImVec2(c.x - g, c.y - g), col, 0.2f * s);
                    d->AddRectFilled(ImVec2(c.x + g, c.y - s), ImVec2(c.x + s, c.y - g), col, 0.2f * s);
                    d->AddRectFilled(ImVec2(c.x - s, c.y + g), ImVec2(c.x - g, c.y + s), col, 0.2f * s);
                    d->AddRectFilled(ImVec2(c.x + g, c.y + g), ImVec2(c.x + s, c.y + s), col, 0.2f * s);
                    break;
                }
                case Icon::Star: {
                    ImVec2 points[10];
                    for (int i = 0; i < 10; ++i) {
                        const float angle = -kPi * 0.5f + i * kPi / 5.0f;
                        const float r = (i % 2 == 0 ? 1.05f : 0.46f) * s;
                        points[i] = ImVec2(c.x + std::cos(angle) * r, c.y + std::sin(angle) * r);
                    }
                    d->AddConcavePolyFilled(points, 10, col);
                    break;
                }
                case Icon::Brush:
                    d->AddLine(ImVec2(c.x + 0.85f * s, c.y - 0.85f * s), ImVec2(c.x - 0.2f * s, c.y + 0.2f * s), col, 0.34f * s);
                    d->AddCircleFilled(ImVec2(c.x - 0.5f * s, c.y + 0.55f * s), 0.42f * s, col);
                    break;
                case Icon::Flask:
                    d->AddRectFilled(ImVec2(c.x - 0.25f * s, c.y - s), ImVec2(c.x + 0.25f * s, c.y - 0.2f * s), col);
                    d->AddTriangleFilled(ImVec2(c.x - 0.25f * s, c.y - 0.3f * s), ImVec2(c.x + 0.25f * s, c.y - 0.3f * s), ImVec2(c.x + 0.95f * s, c.y + 0.9f * s), col);
                    d->AddTriangleFilled(ImVec2(c.x - 0.25f * s, c.y - 0.3f * s), ImVec2(c.x - 0.95f * s, c.y + 0.9f * s), ImVec2(c.x + 0.95f * s, c.y + 0.9f * s), col);
                    break;
                case Icon::List:
                    for (int i = -1; i <= 1; ++i) d->AddRectFilled(ImVec2(c.x - s, c.y + i * 0.6f * s - 0.14f * s), ImVec2(c.x + s, c.y + i * 0.6f * s + 0.14f * s), col, 0.1f * s);
                    break;
                case Icon::Gear:
                    for (int i = 0; i < 8; ++i) {
                        const float a = i * kPi / 4.0f;
                        d->AddLine(ImVec2(c.x + std::cos(a) * 0.6f * s, c.y + std::sin(a) * 0.6f * s), ImVec2(c.x + std::cos(a) * 1.05f * s, c.y + std::sin(a) * 1.05f * s), col, 0.34f * s);
                    }
                    d->AddCircle(c, 0.66f * s, col, 24, 0.3f * s);
                    break;
                case Icon::Heart:
                    d->AddCircleFilled(ImVec2(c.x - 0.45f * s, c.y - 0.3f * s), 0.58f * s, col);
                    d->AddCircleFilled(ImVec2(c.x + 0.45f * s, c.y - 0.3f * s), 0.58f * s, col);
                    d->AddTriangleFilled(ImVec2(c.x - 1.0f * s, c.y - 0.05f * s), ImVec2(c.x + 1.0f * s, c.y - 0.05f * s), ImVec2(c.x, c.y + 1.0f * s), col);
                    break;
            }
        }

        bool PageExists(const std::string& page) {
            const std::vector<std::string> all = Pages::AllCategories();
            return std::find(all.begin(), all.end(), page) != all.end();
        }

        // A rounded flat button: returns true when pressed.
        bool Flat(const char* id, ImVec2 low, ImVec2 high, const Rgba& fill, const Rgba& edge, float round, bool& hovered) {
            ImDrawList* d = ImGui::GetWindowDrawList();
            const bool pressed = Hit(id, low, high, false, hovered);
            Rgba shade = fill;
            if (hovered) {
                shade.r = std::min(shade.r + 0.04f, 1.0f);
                shade.g = std::min(shade.g + 0.05f, 1.0f);
                shade.b = std::min(shade.b + 0.08f, 1.0f);
            }
            d->AddRectFilled(low, high, Col(shade), round);
            d->AddRect(low, high, Col(edge), round, 0, 1.5f);
            return pressed;
        }

        void Text(ImDrawList* d, ImVec2 low, ImVec2 high, const std::string& text, const Rgba& colour, bool centred) {
            ShadowText(d, low, high, text, V(colour), centred);
        }

        void DrawRail(ImVec2 origin) {
            ImDrawList* d = ImGui::GetWindowDrawList();
            const float pitch = 64.0f;
            const float count = static_cast<float>(std::size(kRail));
            const ImVec2 low(origin.x + 12.0f, origin.y + 96.0f);
            const ImVec2 high(low.x + ConsoleDesign::kRailWidth - 20.0f, low.y + pitch * count + 16.0f);
            d->AddRectFilled(low, high, Col(ConsoleDesign::kPanelEdge), 18.0f);
            d->AddRect(low, high, Col(ConsoleDesign::kRowEdge), 18.0f, 0, 1.5f);
            const std::vector<std::string> pages = Pages::Categories();
            for (int i = 0; i < static_cast<int>(std::size(kRail)); ++i) {
                const RailItem& item = kRail[i];
                const std::string target = item.page[0] ? item.page : (pages.empty() ? Pages::kMain : pages.front());
                const bool exists = item.page[0] == 0 || PageExists(target);
                const bool active = search.empty() && (current == target || (item.page[0] == 0 && Tab() == target));
                const float x = (low.x + high.x) * 0.5f;
                const float y = low.y + 8.0f + pitch * (i + 0.5f);
                const ImVec2 a(low.x + 4.0f, y - pitch * 0.5f + 4.0f);
                const ImVec2 b(high.x - 4.0f, y + pitch * 0.5f - 4.0f);
                ImGui::PushID(i);
                bool hovered = false;
                const bool pressed = Hit("rail", a, b, false, hovered);
                if (active) d->AddRectFilled(a, b, Col(ConsoleDesign::kChipActive), 12.0f);
                else if (hovered) d->AddRectFilled(a, b, Col(ConsoleDesign::kRowBg), 12.0f);
                const float alpha = exists ? 1.0f : 0.3f;
                DrawIcon(d, item.icon, ImVec2(x, y), 15.0f, Col(ConsoleDesign::kText, alpha));
                ImGui::PopID();
                if (pressed && exists) {
                    search.clear();
                    typing = Typing::None;
                    Open(target);
                }
            }
        }

        void DrawSearch(ImVec2 low, ImVec2 high) {
            ImDrawList* d = ImGui::GetWindowDrawList();
            ImGui::PushID("console-search");
            bool hovered = false;
            const bool editing = typing == Typing::Search;
            if (Flat("bar", low, high, ConsoleDesign::kPanelEdge, editing ? ConsoleDesign::kCheck : ConsoleDesign::kRowEdge, (high.y - low.y) * 0.3f, hovered)) OpenSearch();
            ImGui::PopID();
            const float cy = (low.y + high.y) * 0.5f;
            const ImVec2 lens(low.x + 30.0f, cy - 2.0f);
            d->AddCircle(lens, 9.0f, Col(ConsoleDesign::kText), 20, 2.6f);
            d->AddLine(ImVec2(lens.x + 6.5f, lens.y + 6.5f), ImVec2(lens.x + 13.0f, lens.y + 13.0f), Col(ConsoleDesign::kText), 3.0f);
            const std::string text = search.empty() ? (editing ? std::string("_") : std::string("Search mods...")) : search + (editing ? "_" : "");
            Text(d, ImVec2(low.x + 58.0f, low.y), ImVec2(high.x - 16.0f, high.y), text, search.empty() && !editing ? ConsoleDesign::kTextDim : ConsoleDesign::kText, false);
        }

        void DrawChips(ImVec2 low, float right) {
            ImDrawList* d = ImGui::GetWindowDrawList();
            const std::vector<std::string> pages = Pages::Categories();
            const float height = ConsoleDesign::kChipHeight;
            float x = low.x;
            const int count = std::min(5, static_cast<int>(pages.size()));
            for (int i = 0; i < count; ++i) {
                const std::string label = Pages::Label(pages[i]);
                const float width = ImGui::CalcTextSize(label.c_str()).x + 66.0f;
                if (x + width > right) break;
                const bool active = search.empty() && Tab() == pages[i];
                ImGui::PushID(i);
                bool hovered = false;
                const ImVec2 a(x, low.y);
                const ImVec2 b(x + width, low.y + height);
                const bool pressed = Hit("chip", a, b, false, hovered);
                if (active) d->AddRectFilled(a, b, Col(ConsoleDesign::kChipActive), height * 0.32f);
                else if (hovered) d->AddRectFilled(a, b, Col(ConsoleDesign::kRowBg), height * 0.32f);
                d->AddCircleFilled(ImVec2(a.x + 26.0f, low.y + height * 0.5f), 7.0f, Col(active ? ConsoleDesign::kText : ConsoleDesign::kTextDim));
                Text(d, ImVec2(a.x + 44.0f, a.y), ImVec2(b.x - 10.0f, b.y), label, active ? ConsoleDesign::kText : ConsoleDesign::kTextDim, false);
                ImGui::PopID();
                if (pressed) {
                    search.clear();
                    typing = Typing::None;
                    Open(pages[i]);
                }
                x += width + 14.0f;
            }
        }

        void DrawHeaderBar(ImVec2 low, ImVec2 high) {
            using namespace ConsoleDesign;
            ImDrawList* d = ImGui::GetWindowDrawList();
            d->AddRectFilled(low, high, Col(ConsoleDesign::kHeaderBar), 14.0f);
            d->AddRect(low, high, Col(ConsoleDesign::kRowEdge), 14.0f, 0, 1.5f);
            float right = high.x - 16.0f;
            {
                // "2D mode" chip (toggles Follow Hand) and "UI" chip (opens Menu Settings)
                const float top = low.y + 8.0f;
                const float bottom = high.y - 8.0f;
                const float mid = (top + bottom) * 0.5f;
                struct Pill {
                    const char* id;
                    const char* label;
                    float width;
                    bool on;
                    bool arrow;
                };
                const Pill pills[] = {{"mode", "2D mode", 112.0f, !Options::docked.On(), false}, {"ui", "UI", 76.0f, false, true}};
                for (const Pill& pill : pills) {
                    const ImVec2 a(right - pill.width, top);
                    const ImVec2 b(right, bottom);
                    ImGui::PushID(pill.id);
                    bool hovered = false;
                    const bool pressed = Hit("pill", a, b, false, hovered);
                    ImGui::PopID();
                    d->AddRectFilled(a, b, Col(pill.on ? kCheck : kPanelBg, hovered ? 1.0f : 0.92f), (bottom - top) * 0.5f);
                    d->AddRect(a, b, Col(kRowEdge), (bottom - top) * 0.5f, 0, 1.5f);
                    Text(d, ImVec2(a.x + 14.0f, a.y), ImVec2(b.x - (pill.arrow ? 34.0f : 10.0f), b.y), pill.label, kText, !pill.arrow);
                    if (pill.arrow) d->AddTriangleFilled(ImVec2(b.x - 30.0f, mid - 4.0f), ImVec2(b.x - 14.0f, mid - 4.0f), ImVec2(b.x - 22.0f, mid + 6.0f), Col(kText));
                    if (pressed && pill.arrow && PageExists("Menu Settings")) {
                        search.clear();
                        Open("Menu Settings");
                    } else if (pressed && !pill.arrow) {
                        Options::docked.Set(Options::docked.On() ? 0.0f : 1.0f);
                    }
                    right = a.x - 10.0f;
                }
            }
            const std::string back = search.empty() ? Back() : std::string();
            float textLow = low.x + 16.0f;
            if (!back.empty() && back != Pages::kMain) {
                ImGui::PushID("console-back");
                bool hovered = false;
                if (Hit("back", low, ImVec2(low.x + 56.0f, high.y), false, hovered)) Open(back);
                ImGui::PopID();
                const float cy = (low.y + high.y) * 0.5f;
                d->AddLine(ImVec2(low.x + 30.0f, cy - 9.0f), ImVec2(low.x + 20.0f, cy), Col(ConsoleDesign::kText), 3.0f);
                d->AddLine(ImVec2(low.x + 20.0f, cy), ImVec2(low.x + 30.0f, cy + 9.0f), Col(ConsoleDesign::kText), 3.0f);
                textLow = low.x + 64.0f;
            }
            Text(d, ImVec2(textLow, low.y), ImVec2(right, high.y), PageTitle(), ConsoleDesign::kText, false);
        }

        void TextFit(ImDrawList* d, ImVec2 pos, float size, ImU32 colour, const std::string& text, float room) {
            if (room <= 4.0f) return;
            d->PushClipRect(ImVec2(pos.x, pos.y - 2.0f), ImVec2(pos.x + room, pos.y + size + 4.0f), true);
            d->AddText(ImGui::GetFont(), size, pos, colour, text.c_str());
            d->PopClipRect();
        }

        void DrawTick(ImDrawList* d, ImVec2 c, float s, ImU32 col) {
            d->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x - s * 0.3f, c.y + s * 0.7f), col, 2.6f);
            d->AddLine(ImVec2(c.x - s * 0.3f, c.y + s * 0.7f), ImVec2(c.x + s, c.y - s * 0.6f), col, 2.6f);
        }

        // One mod / setting row: star button, title + description, control on the right.
        void DrawModRow(Row& row, int index, ImVec2 low, ImVec2 high) {
            using namespace ConsoleDesign;
            const Entrance entrance = Enter(index);
            if (!entrance.visible) return;
            low.x += entrance.slide;
            high.x += entrance.slide;
            const float alpha = entrance.alpha;
            ImDrawList* d = ImGui::GetWindowDrawList();
            const float height = high.y - low.y;
            const float cy = low.y + height * 0.5f;
            const bool slider = row.Steps() && row.setting->kind != SettingKind::Choice;
            const bool chooser = row.Steps() && row.setting->kind == SettingKind::Choice;
            const bool toggle = !row.Steps() && !row.fixed;
            const bool link = !row.Steps() && row.fixed;
            ImGui::PushID(index);

            bool hovered = false;
            const bool pressed = Hit("card", low, high, false, hovered);
            const Rgba fill{kRowBg.r + (hovered ? 0.03f : 0.0f), kRowBg.g + (hovered ? 0.04f : 0.0f), kRowBg.b + (hovered ? 0.06f : 0.0f), 1.0f};
            d->AddRectFilled(low, high, Col(fill, alpha), 16.0f);
            d->AddRect(low, high, Col(row.active && link ? kCheck : kRowEdge, alpha), 16.0f, 0, row.active && link ? 2.4f : 1.5f);

            // Left badge: star button for mods, a plain icon for pages and settings
            const ImVec2 badge(low.x + 14.0f + 23.0f, cy);
            const bool favourite = row.mod && row.mod->favourite.load();
            d->AddCircleFilled(badge, 23.0f, Col(favourite ? Rgba{0.30f, 0.24f, 0.07f, 1.0f} : kChipActive, alpha));
            if (favourite) d->AddCircle(badge, 23.0f, Col(kStarOn, alpha), 28, 2.0f);
            if (row.mod) {
                bool starHover = false;
                if (Hit("star", ImVec2(badge.x - 25.0f, cy - 25.0f), ImVec2(badge.x + 25.0f, cy + 25.0f), false, starHover)) ToggleFavourite(*row.mod);
                DrawIcon(d, Icon::Star, badge, starHover ? 14.0f : 12.5f, Col(favourite ? kStarOn : kText, alpha));
            } else {
                DrawIcon(d, row.Steps() ? Icon::Gear : (link ? Icon::Grid : Icon::List), badge, 11.0f, Col(kText, alpha));
            }

            // Right control
            float zone = 16.0f;
            if (slider) zone = 330.0f;
            else if (chooser) zone = 290.0f;
            else if (toggle) zone = 102.0f;
            else zone = row.target.empty() ? 16.0f : 58.0f;
            const float zoneLeft = high.x - zone;

            if (toggle) {
                const ImVec2 a(high.x - 86.0f, cy - 18.0f);
                const ImVec2 b(high.x - 16.0f, cy + 18.0f);
                d->AddRectFilled(a, b, Col(row.active ? Rgba{0.62f, 0.70f, 0.92f, 1.0f} : kTrack, alpha), 18.0f);
                d->AddCircleFilled(ImVec2(row.active ? b.x - 18.0f : a.x + 18.0f, cy), 13.0f, Col(row.active ? Rgba{0.10f, 0.12f, 0.20f, 1.0f} : kKnob, alpha));
            } else if (slider) {
                Setting& setting = *row.setting;
                const float x0 = zoneLeft + 8.0f;
                const float x1 = high.x - 86.0f;
                ImGui::SetCursorScreenPos(ImVec2(x0 - 10.0f, low.y));
                ImGui::InvisibleButton("slide", ImVec2(x1 - x0 + 20.0f, height));
                if (ImGui::IsItemActive()) {
                    const float t = std::clamp((ImGui::GetIO().MousePos.x - x0) / (x1 - x0), 0.0f, 1.0f);
                    float value = setting.minimum + t * (setting.maximum - setting.minimum);
                    if (setting.step > 0.0f) value = setting.minimum + std::round((value - setting.minimum) / setting.step) * setting.step;
                    setting.Set(value);
                }
                const float span = setting.maximum - setting.minimum;
                const float t = span > 0.0f ? std::clamp((setting.Float() - setting.minimum) / span, 0.0f, 1.0f) : 0.0f;
                d->AddRectFilled(ImVec2(x0, cy - 3.0f), ImVec2(x1, cy + 3.0f), Col(kTrack, alpha), 3.0f);
                d->AddRectFilled(ImVec2(x0, cy - 3.0f), ImVec2(x0 + (x1 - x0) * t, cy + 3.0f), Col(kText, alpha), 3.0f);
                d->AddCircleFilled(ImVec2(x0 + (x1 - x0) * t, cy), ImGui::IsItemActive() ? 13.0f : 11.0f, Col(kKnob, alpha));
                Text(d, ImVec2(x1 + 16.0f, low.y), ImVec2(high.x - 12.0f, high.y), setting.Text(), kText, false);
            } else if (chooser) {
                Setting& setting = *row.setting;
                const bool repeat = Options::holdRepeat.On();
                const ImVec2 la(zoneLeft, cy - 20.0f);
                const ImVec2 ra(high.x - 56.0f, cy - 20.0f);
                bool h1 = false, h2 = false;
                ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, repeat);
                const bool less = Hit("less", la, ImVec2(la.x + 40.0f, la.y + 40.0f), repeat, h1);
                const bool more = Hit("more", ra, ImVec2(ra.x + 40.0f, ra.y + 40.0f), repeat, h2);
                ImGui::PopItemFlag();
                if (less) setting.Step(-1);
                if (more) setting.Step(1);
                d->AddRectFilled(la, ImVec2(la.x + 40.0f, la.y + 40.0f), Col(h1 ? kChipActive : kPanelEdge, alpha), 12.0f);
                d->AddRectFilled(ra, ImVec2(ra.x + 40.0f, ra.y + 40.0f), Col(h2 ? kChipActive : kPanelEdge, alpha), 12.0f);
                d->AddLine(ImVec2(la.x + 24.0f, la.y + 12.0f), ImVec2(la.x + 15.0f, la.y + 20.0f), Col(kText, alpha), 2.8f);
                d->AddLine(ImVec2(la.x + 15.0f, la.y + 20.0f), ImVec2(la.x + 24.0f, la.y + 28.0f), Col(kText, alpha), 2.8f);
                d->AddLine(ImVec2(ra.x + 16.0f, ra.y + 12.0f), ImVec2(ra.x + 25.0f, ra.y + 20.0f), Col(kText, alpha), 2.8f);
                d->AddLine(ImVec2(ra.x + 25.0f, ra.y + 20.0f), ImVec2(ra.x + 16.0f, ra.y + 28.0f), Col(kText, alpha), 2.8f);
                Text(d, ImVec2(la.x + 46.0f, low.y), ImVec2(ra.x - 6.0f, high.y), setting.Text(), kText, true);
            } else if (!row.target.empty()) {
                const ImVec2 c(high.x - 30.0f, cy);
                d->AddLine(ImVec2(c.x - 5.0f, c.y - 10.0f), ImVec2(c.x + 5.0f, c.y), Col(kTextDim, alpha), 3.0f);
                d->AddLine(ImVec2(c.x + 5.0f, c.y), ImVec2(c.x - 5.0f, c.y + 10.0f), Col(kTextDim, alpha), 3.0f);
            }

            // Title and description
            const float textX = low.x + 14.0f + 46.0f + 16.0f;
            const float room = zoneLeft - 12.0f - textX;
            const float size = ImGui::GetFontSize();
            const bool described = !row.tooltip.empty() && !slider && !chooser;
            if (described) {
                TextFit(d, ImVec2(textX, cy - size * 0.98f), size, Col(kText, alpha), row.label, room);
                TextFit(d, ImVec2(textX, cy + size * 0.05f), size * 0.7f, Col(kTextDim, alpha), row.tooltip, room);
            } else {
                TextFit(d, ImVec2(textX, cy - size * 0.5f), size, Col(kText, alpha), row.label, room);
            }

            if (pressed && row.click && !slider && !chooser) row.click();
            ImGui::PopID();
        }

        int sideTab = 0;  // 0 = Enabled, 1 = Favorites

        void DrawSide(ImVec2 pos) {
            using namespace ConsoleDesign;
            ImGui::SetNextWindowPos(pos);
            ImGui::SetNextWindowSize(ImVec2(kSideWidth, kSideHeight));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::Begin("Blooded.AC Side", nullptr, kPanelFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();

            ImDrawList* d = ImGui::GetWindowDrawList();
            const ImVec2 origin = ImGui::GetWindowPos();
            const ImVec2 end(origin.x + kSideWidth, origin.y + kSideHeight);
            d->AddRectFilled(origin, end, Col(kPanelBg), kRounding);
            d->AddRect(origin, end, Col(kPanelEdge), kRounding, 0, 4.0f);
            d->AddRect(ImVec2(origin.x + 2.0f, origin.y + 2.0f), ImVec2(end.x - 2.0f, end.y - 2.0f), Col(kRowEdge, 0.7f), kRounding, 0, 1.5f);

            std::vector<Mod*> enabled;
            std::vector<Mod*> favourites;
            for (const auto& mod : Registry::Mods()) {
                if (!mod->Shown()) continue;
                if (mod->enabled.load()) enabled.push_back(mod.get());
                if (mod->favourite.load()) favourites.push_back(mod.get());
            }

            // Tabs
            const float tabHeight = 56.0f;
            const float half = (kSideWidth - 24.0f) * 0.5f;
            const char* names[] = {"Enabled", "Favorites"};
            const size_t counts[] = {enabled.size(), favourites.size()};
            for (int i = 0; i < 2; ++i) {
                const ImVec2 a(origin.x + 12.0f + half * i, origin.y + 12.0f);
                const ImVec2 b(a.x + half, a.y + tabHeight);
                ImGui::PushID(i);
                bool hovered = false;
                if (Hit("tab", a, b, false, hovered)) sideTab = i;
                ImGui::PopID();
                d->AddRectFilled(a, b, Col(sideTab == i ? kChipActive : kRowBg), 14.0f);
                const std::string number = std::to_string(counts[i]);
                const float numberWidth = ImGui::CalcTextSize(number.c_str()).x + 18.0f;
                const float labelWidth = ImGui::CalcTextSize(names[i]).x;
                const float start = (a.x + b.x) * 0.5f - (labelWidth + 10.0f + numberWidth) * 0.5f;
                Text(d, ImVec2(start, a.y), ImVec2(start + labelWidth + 4.0f, b.y), names[i], sideTab == i ? kText : kTextDim, false);
                const ImVec2 na(start + labelWidth + 10.0f, a.y + 14.0f);
                const ImVec2 nb(na.x + numberWidth, b.y - 14.0f);
                d->AddRectFilled(na, nb, Col(kText), 8.0f);
                Text(d, na, nb, number, kPanelEdge, true);
            }

            // List
            const std::vector<Mod*>& list = sideTab == 0 ? enabled : favourites;
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + tabHeight + 24.0f));
            ImGui::BeginChild("console-side-list", ImVec2(kSideWidth, kSideHeight - tabHeight - 34.0f), false, ImGuiWindowFlags_NoBackground);
            ImDrawList* cd = ImGui::GetWindowDrawList();
            for (int i = 0; i < static_cast<int>(list.size()); ++i) {
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const ImVec2 b(a.x + kSideWidth - 24.0f, a.y + 44.0f);
                ImGui::PushID(i);
                bool hovered = false;
                const bool pressed = Hit("entry", ImVec2(a.x + 12.0f, a.y), b, false, hovered);
                ImGui::PopID();
                if (hovered) cd->AddRectFilled(ImVec2(a.x + 12.0f, a.y), b, Col(kRowBg), 10.0f);
                const ImVec2 c(a.x + 40.0f, a.y + 22.0f);
                cd->AddCircleFilled(c, 15.0f, Col(sideTab == 0 ? kCheck : Rgba{0.30f, 0.24f, 0.07f, 1.0f}));
                if (sideTab == 0) DrawTick(cd, c, 7.0f, Col(kText));
                else DrawIcon(cd, Icon::Star, c, 8.5f, Col(kStarOn));
                Text(cd, ImVec2(a.x + 68.0f, a.y), ImVec2(b.x - 6.0f, b.y), list[i]->name, kText, false);
                if (pressed && !list[i]->category.empty() && PageExists(list[i]->category)) {
                    search.clear();
                    typing = Typing::None;
                    Open(list[i]->category);
                }
                ImGui::SetCursorScreenPos(ImVec2(a.x, a.y));
                ImGui::Dummy(ImVec2(kSideWidth - 24.0f, 48.0f));
            }
            if (list.empty()) ImGui::TextDisabled(sideTab == 0 ? "  Nothing enabled" : "  No favorites yet");
            ImGui::EndChild();
            ImGui::End();
        }

        void Draw(float screenWidth) {
            using namespace ConsoleDesign;
            const float total = kPanelWidth + kGap + kSideWidth;
            const float startX = std::max((screenWidth - total) * 0.5f, 0.0f);
            ImGui::SetNextWindowPos(ImVec2(startX, 10.0f));
            ImGui::SetNextWindowSize(ImVec2(kPanelWidth, kMenuHeight - 20.0f));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::Begin("Blooded.AC", nullptr, kPanelFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();

            ImDrawList* d = ImGui::GetWindowDrawList();
            const ImVec2 origin = ImGui::GetWindowPos();
            const float width = ImGui::GetWindowWidth();
            const float height = ImGui::GetWindowHeight();
            const ImVec2 end(origin.x + width, origin.y + height);

            // Shell
            d->AddRectFilled(origin, end, Col(kPanelBg), kRounding);
            d->AddRect(origin, end, Col(kPanelEdge), kRounding, 0, 4.0f);
            d->AddRect(ImVec2(origin.x + 2.0f, origin.y + 2.0f), ImVec2(end.x - 2.0f, end.y - 2.0f), Col(kRowEdge, 0.7f), kRounding, 0, 1.5f);

            DrawRail(origin);

            const float left = origin.x + kRailWidth + 24.0f;
            const float right = end.x - 22.0f;
            float y = origin.y + 18.0f;
            DrawSearch(ImVec2(left, y), ImVec2(right, y + kSearchHeight));
            y += kSearchHeight + 14.0f;
            DrawChips(ImVec2(left, y), right);
            y += kChipHeight + 12.0f;
            DrawHeaderBar(ImVec2(left, y), ImVec2(right, y + kHeaderHeight));
            y += kHeaderHeight + 12.0f;

            // Rows
            ImGui::SetCursorScreenPos(ImVec2(left, y));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::BeginChild("console-rows", ImVec2(right - left, end.y - y - 56.0f), false, ImGuiWindowFlags_NoBackground);
            std::vector<Row> rows = CurrentRows();
            for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const float rowWidth = ImGui::GetContentRegionAvail().x;
                DrawModRow(rows[i], std::min(i, 12), at, ImVec2(at.x + rowWidth, at.y + kRowHeight));
                ImGui::SetCursorScreenPos(at);
                ImGui::Dummy(ImVec2(rowWidth, kRowHeight + kRowGap));
            }
            if (rows.empty()) ImGui::TextDisabled("Nothing here yet");
            ImGui::EndChild();
            ImGui::PopStyleVar();

            DrawTip(ImVec2(left, end.y - 50.0f), ImVec2(right, end.y - 10.0f));
            ImGui::End();

            DrawSide(ImVec2(startX + kPanelWidth + kGap, 10.0f));
        }
    }

    void DrawConsoleLayout(float width) { Console::Draw(width); }
}

namespace MenuState {
    Size Animate(bool open) {
        static double last = Runtime::Now();
        static float progress = 0.0f;
        const double now = Runtime::Now();
        const float step = static_cast<float>(std::min(now - last, 0.05)) / 0.28f;
        last = now;
        progress = std::clamp(progress + (open ? step : -step), 0.0f, 1.0f);
        if (progress <= 0.0f) return {false, 0.0f, 0.0f, 0.0f};
        const float inverse = 1.0f - progress;
        const float eased = 1.0f - 2.70158f * inverse * inverse * inverse + 1.70158f * inverse * inverse;
        const float alpha = progress * progress * (3.0f - 2.0f * progress);
        const float scale = std::max(eased, 0.015f);
        return {true, scale, scale, alpha};
    }
}

namespace XrMenuBridge {
    void SetupImGui() {
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.KeyRepeatDelay = 0.4f;
        io.KeyRepeatRate = 0.08f;
        io.ConfigErrorRecovery = true;
        io.ConfigErrorRecoveryEnableAssert = false;
        io.ConfigErrorRecoveryEnableDebugLog = false;
        io.ConfigErrorRecoveryEnableTooltip = false;

        std::error_code error;
        const char* path = "/system/fonts/Roboto-Regular.ttf";
        if (!std::filesystem::exists(path, error) || !io.Fonts->AddFontFromFileTTF(path)) io.Fonts->AddFontDefaultVector();

        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(20.0f, 16.0f);
        style.FramePadding = ImVec2(12.0f, 8.0f);
        style.ItemSpacing = ImVec2(10.0f, 9.0f);
        style.ScrollbarSize = 22.0f;
        XrOverlay::Get().SetAHoldEnabled(true);
    }

    void DrawOnRenderThread(float width, float) {
        UpdateLook();
        hoveredTip.clear();
        if (MenuState::hudMode.load()) {
            DrawArrayList(width);
            DrawToasts(width);
            return;
        }
        XrOverlay::Get().SetDocked(Options::docked.On());
        if (Options::panelDesign.Int() == ConsoleDesign::kConsole) DrawConsoleLayout(width);
        else if (Options::layout.Int() == 1) DrawSidebarLayout(width);
        else DrawTabsLayout(width);
        XrOverlay::Get().SetKeyboardWanted(typing != Typing::None);
        if (typing != Typing::None) DrawKeyboard(width);
        DrawToasts(width);
    }

    void SetOverlayVisible(bool visible) {
        if (visible && !wasVisible) {
            menuOpened = ImGui::GetTime();
            current = Pages::Remembered();
            pageOpened = menuOpened;
        }
        if (!visible && wasVisible) typing = Typing::None;
        wasVisible = visible;
    }

    void SetAnimationAlpha(float alpha) { animationAlpha = std::clamp(alpha, 0.0f, 1.0f); }

    bool Ready() { return XrOverlay::Get().IsImGuiReady(); }
    void EnableImGuiMode() { XrOverlay::Get().SetAHoldEnabled(true); }
    void ShowImGui(bool show) { XrOverlay::Get().SetExternalMenuVisible(show); }
    void OpenTextKeyboard() { typing = Typing::Search; }
    void Notify(const std::string& title, const std::string& message) { Runtime::Notify(title, message); }
    void Publish() { Config::MarkDirty(); }
}
