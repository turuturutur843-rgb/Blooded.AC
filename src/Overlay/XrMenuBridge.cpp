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

        enum class Icon { Home, Music, Grid, Star, Brush, Flask, List, Gear, Heart, Runner, Person, Gun, Cube, Shield, Dot };

        ImU32 Dim(ImU32 colour, float factor) {
            ImVec4 v = ImGui::ColorConvertU32ToFloat4(colour);
            v.w *= factor;
            return ImGui::ColorConvertFloat4ToU32(v);
        }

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
                case Icon::Runner:
                    d->AddCircleFilled(ImVec2(c.x + 0.3f * s, c.y - 0.82f * s), 0.27f * s, col);
                    d->AddLine(ImVec2(c.x + 0.1f * s, c.y - 0.4f * s), ImVec2(c.x - 0.15f * s, c.y + 0.2f * s), col, 0.3f * s);
                    d->AddLine(ImVec2(c.x + 0.05f * s, c.y - 0.3f * s), ImVec2(c.x + 0.75f * s, c.y - 0.05f * s), col, 0.24f * s);
                    d->AddLine(ImVec2(c.x + 0.05f * s, c.y - 0.3f * s), ImVec2(c.x - 0.6f * s, c.y - 0.2f * s), col, 0.24f * s);
                    d->AddLine(ImVec2(c.x - 0.15f * s, c.y + 0.2f * s), ImVec2(c.x + 0.35f * s, c.y + 0.55f * s), col, 0.28f * s);
                    d->AddLine(ImVec2(c.x + 0.35f * s, c.y + 0.55f * s), ImVec2(c.x + 0.2f * s, c.y + 1.0f * s), col, 0.28f * s);
                    d->AddLine(ImVec2(c.x - 0.15f * s, c.y + 0.2f * s), ImVec2(c.x - 0.6f * s, c.y + 0.6f * s), col, 0.28f * s);
                    d->AddLine(ImVec2(c.x - 0.6f * s, c.y + 0.6f * s), ImVec2(c.x - 0.95f * s, c.y + 0.85f * s), col, 0.28f * s);
                    break;
                case Icon::Person:
                    d->AddCircleFilled(ImVec2(c.x, c.y - 0.45f * s), 0.42f * s, col);
                    d->AddRectFilled(ImVec2(c.x - 0.85f * s, c.y + 0.15f * s), ImVec2(c.x + 0.85f * s, c.y + 1.0f * s), col, 0.7f * s, ImDrawFlags_RoundCornersTop);
                    break;
                case Icon::Gun:
                    d->AddRectFilled(ImVec2(c.x - 1.05f * s, c.y - 0.55f * s), ImVec2(c.x + 0.95f * s, c.y + 0.05f * s), col, 0.12f * s);
                    d->AddQuadFilled(ImVec2(c.x + 0.05f * s, c.y), ImVec2(c.x + 0.6f * s, c.y), ImVec2(c.x + 0.4f * s, c.y + 0.95f * s), ImVec2(c.x - 0.1f * s, c.y + 0.95f * s), col);
                    d->AddLine(ImVec2(c.x - 0.25f * s, c.y + 0.05f * s), ImVec2(c.x - 0.25f * s, c.y + 0.4f * s), col, 0.16f * s);
                    d->AddLine(ImVec2(c.x - 0.25f * s, c.y + 0.4f * s), ImVec2(c.x + 0.05f * s, c.y + 0.4f * s), col, 0.16f * s);
                    break;
                case Icon::Cube: {
                    const ImVec2 top(c.x, c.y - 1.0f * s), tr(c.x + 0.9f * s, c.y - 0.5f * s), br(c.x + 0.9f * s, c.y + 0.55f * s);
                    const ImVec2 bottom(c.x, c.y + 1.0f * s), bl(c.x - 0.9f * s, c.y + 0.55f * s), tl(c.x - 0.9f * s, c.y - 0.5f * s), mid(c.x, c.y);
                    d->AddQuadFilled(top, tr, ImVec2(c.x, c.y + 0.02f * s), tl, col);
                    d->AddQuadFilled(tl, mid, bottom, bl, Dim(col, 0.62f));
                    d->AddQuadFilled(mid, tr, br, bottom, Dim(col, 0.4f));
                    break;
                }
                case Icon::Shield: {
                    const ImVec2 points[5] = {ImVec2(c.x - 0.85f * s, c.y - 0.85f * s), ImVec2(c.x + 0.85f * s, c.y - 0.85f * s), ImVec2(c.x + 0.85f * s, c.y + 0.1f * s),
                                              ImVec2(c.x, c.y + 1.05f * s), ImVec2(c.x - 0.85f * s, c.y + 0.1f * s)};
                    d->AddPolyline(points, 5, col, ImDrawFlags_Closed, 0.24f * s);
                    break;
                }
                case Icon::Dot:
                    d->AddCircleFilled(c, 0.5f * s, col);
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

        // Panel frame: thick dark outline plus a thin lighter line just inside it.
        void Frame(ImDrawList* d, ImVec2 low, ImVec2 high, float round) {
            using namespace ConsoleDesign;
            d->AddRectFilled(low, high, Col(kPanelBg), round);
            d->AddRect(low, high, Col(kPanelEdge), round, 0, S(3.5f));
            d->AddRect(ImVec2(low.x + S(2.5f), low.y + S(2.5f)), ImVec2(high.x - S(2.5f), high.y - S(2.5f)), Col(kRowEdge, 0.7f), round - S(2.0f), 0, S(1.2f));
        }

        // Icon centres, relative to the panel top (measured from the screenshot).
        const float kRailY[] = {160.0f, 208.0f, 253.0f, 295.0f, 335.0f, 376.0f, 416.0f, 460.0f, 500.0f};

        void DrawRail(ImVec2 origin) {
            using namespace ConsoleDesign;
            ImDrawList* d = ImGui::GetWindowDrawList();
            const ImVec2 low(origin.x, origin.y + S(kRailTop));
            const ImVec2 high(origin.x + S(kRailWidth), origin.y + S(kRailTop + kRailHeight));
            Frame(d, low, high, S(16.0f));
            for (int i = 0; i < static_cast<int>(std::size(kRail)); ++i) {
                const RailItem& item = kRail[i];
                const std::string target = item.page[0] ? item.page : Pages::kMain;  // Home lists every category, like the Classic tabs
                const bool exists = item.page[0] == 0 || PageExists(target);
                const bool active = search.empty() && current == target;
                const float x = origin.x + S(kRailWidth * 0.5f);
                const float y = origin.y + S(kRailY[i]);
                const ImVec2 a(low.x + S(5.0f), y - S(20.0f));
                const ImVec2 b(high.x - S(8.0f), y + S(20.0f));
                ImGui::PushID(i);
                bool hovered = false;
                const bool pressed = Hit("rail", a, b, false, hovered);
                if (active) d->AddRectFilled(a, b, Col(kChipActive), S(10.0f));
                else if (hovered) d->AddRectFilled(a, b, Col(kRowBg), S(10.0f));
                ImGui::PopID();
                DrawIcon(d, item.icon, ImVec2(x, y), S(12.5f), Col(kText, exists ? 1.0f : 0.3f));
                if (pressed && exists) {
                    search.clear();
                    typing = Typing::None;
                    Open(target);
                }
            }
        }

        void Bold(ImDrawList* d, ImVec2 pos, float size, ImU32 col, const char* text) {
            d->AddText(ImGui::GetFont(), size, pos, col, text);
            d->AddText(ImGui::GetFont(), size, ImVec2(pos.x + size * 0.035f, pos.y), col, text);
        }

        float TextWidth(float size, const std::string& text) { return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x; }

        // The five chips of the mock-up and the page each one opens.
        struct Chip {
            const char* label;
            Icon icon;
            const char* page;
        };
        const Chip kChips[] = {
                {"Movement", Icon::Runner, "Movement"}, {"Player", Icon::Person, "Yourself"}, {"Gun Mods", Icon::Gun, "Weapons"},
                {"Items", Icon::Cube, "Items"},         {"Protection", Icon::Shield, "Whitelist"},
        };

        // Icon shown in the header bar for the current top-level page.
        bool HeaderIcon(Icon& icon) {
            const std::string top = Tab();
            for (const Chip& chip : kChips) {
                if (top == chip.page) {
                    icon = chip.icon;
                    return true;
                }
            }
            for (const RailItem& item : kRail) {
                if (item.page[0] && current == item.page) {
                    icon = item.icon;
                    return true;
                }
            }
            return false;
        }

        void DrawSearch(ImVec2 low, ImVec2 high) {
            using namespace ConsoleDesign;
            ImDrawList* d = ImGui::GetWindowDrawList();
            ImGui::PushID("console-search");
            bool hovered = false;
            const bool editing = typing == Typing::Search;
            if (Flat("bar", low, high, Rgba{0.035f, 0.042f, 0.062f, 1.0f}, editing ? kCheck : kRowEdge, S(12.0f), hovered)) OpenSearch();
            ImGui::PopID();
            const float cy = (low.y + high.y) * 0.5f;
            const ImVec2 lens(low.x + S(20.0f), cy - S(1.5f));
            d->AddCircle(lens, S(7.5f), Col(kText), 20, S(2.3f));
            d->AddLine(ImVec2(lens.x + S(5.5f), lens.y + S(5.5f)), ImVec2(lens.x + S(10.5f), lens.y + S(10.5f)), Col(kText), S(2.6f));
            const float size = S(17.0f);
            const std::string text = search.empty() ? (editing ? std::string("_") : std::string("Search mods...")) : search + (editing ? "_" : "");
            d->PushClipRect(ImVec2(low.x + S(44.0f), low.y), ImVec2(high.x - S(12.0f), high.y), true);
            d->AddText(ImGui::GetFont(), size, ImVec2(low.x + S(44.0f), cy - size * 0.5f), Col(kText, search.empty() && !editing ? 0.92f : 1.0f), text.c_str());
            d->PopClipRect();
        }

        void DrawChips(float y, float left, float right) {
            using namespace ConsoleDesign;
            ImDrawList* d = ImGui::GetWindowDrawList();
            const float size = S(17.0f);
            const float height = S(35.0f);
            const float gap = S(30.0f);
            float widths[std::size(kChips)];
            float total = -gap;
            for (size_t i = 0; i < std::size(kChips); ++i) {
                widths[i] = S(40.0f) + TextWidth(size, kChips[i].label) + S(14.0f);
                total += widths[i] + gap;
            }
            float x = (left + right) * 0.5f - total * 0.5f;
            for (int i = 0; i < static_cast<int>(std::size(kChips)); ++i) {
                const Chip& chip = kChips[i];
                const bool exists = PageExists(chip.page);
                const bool active = search.empty() && Tab() == chip.page;
                const ImVec2 a(x, y);
                const ImVec2 b(x + widths[i], y + height);
                ImGui::PushID(i);
                bool hovered = false;
                const bool pressed = Hit("chip", a, b, false, hovered);
                ImGui::PopID();
                if (active) d->AddRectFilled(a, b, Col(kChipActive), S(12.0f));
                else if (hovered) d->AddRectFilled(a, b, Col(kRowBg), S(12.0f));
                const float alpha = exists ? 1.0f : 0.35f;
                DrawIcon(d, chip.icon, ImVec2(a.x + S(21.0f), y + height * 0.5f), S(9.5f), Col(kText, alpha));
                d->AddText(ImGui::GetFont(), size, ImVec2(a.x + S(40.0f), y + height * 0.5f - size * 0.5f), Col(kText, alpha), chip.label);
                if (pressed && exists) {
                    search.clear();
                    typing = Typing::None;
                    Open(chip.page);
                }
                x += widths[i] + gap;
            }
        }

        void DrawHeaderBar(ImVec2 low, ImVec2 high) {
            using namespace ConsoleDesign;
            ImDrawList* d = ImGui::GetWindowDrawList();
            const float round = S(10.0f);
            d->AddRectFilled(low, high, Col(Rgba{0.235f, 0.285f, 0.41f, 1.0f}), round);
            d->AddRectFilled(low, ImVec2(high.x, (low.y + high.y) * 0.5f), Col(Rgba{0.32f, 0.38f, 0.54f, 0.55f}), round, ImDrawFlags_RoundCornersTop);
            d->AddRect(low, high, Col(Rgba{0.40f, 0.46f, 0.63f, 0.8f}), round, 0, S(1.2f));

            const std::string back = search.empty() ? Back() : std::string();
            const bool hasBack = !back.empty() && back != Pages::kMain;
            if (hasBack) {
                ImGui::PushID("console-back");
                bool hovered = false;
                if (Hit("back", low, ImVec2(low.x + S(48.0f), high.y), false, hovered)) Open(back);
                ImGui::PopID();
                const float cy = (low.y + high.y) * 0.5f;
                d->AddLine(ImVec2(low.x + S(26.0f), cy - S(8.0f)), ImVec2(low.x + S(18.0f), cy), Col(kText), S(2.6f));
                d->AddLine(ImVec2(low.x + S(18.0f), cy), ImVec2(low.x + S(26.0f), cy + S(8.0f)), Col(kText), S(2.6f));
            }

            // Centred: icon + bold title
            const float size = S(18.0f);
            const std::string title = PageTitle();
            Icon icon = Icon::Dot;
            const bool hasIcon = search.empty() && HeaderIcon(icon);
            const float iconRoom = hasIcon ? S(26.0f) : 0.0f;
            const float room = (high.x - low.x) - S(110.0f);
            const float text = std::min(TextWidth(size, title), room);
            float x = (low.x + high.x) * 0.5f - (iconRoom + text) * 0.5f;
            const float cy = (low.y + high.y) * 0.5f;
            if (hasIcon) DrawIcon(d, icon, ImVec2(x + S(9.0f), cy), S(9.0f), Col(kText));
            d->PushClipRect(ImVec2(x + iconRoom, low.y), ImVec2(x + iconRoom + text + S(2.0f), high.y), true);
            Bold(d, ImVec2(x + iconRoom, cy - size * 0.5f), size, Col(kText), title.c_str());
            d->PopClipRect();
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

        // Row geometry (screenshot px, scaled with S()): every row is kRowH high, rows are kRowPitch apart.
        constexpr float kRowH = 46.0f;
        constexpr float kRowPitch = 52.0f;
        constexpr float kCategoryH = 48.0f;
        constexpr float kCategoryGap = 15.0f;  // extra space after the category row
        constexpr float kRowRound = 12.0f;
        constexpr float kBadgeX = 30.0f;       // badge centre from the row's left edge
        constexpr float kBadgeR = 19.0f;
        constexpr float kTextX = 71.0f;        // title x from the row's left edge

        // Dark circle that holds a star or an icon.
        void DrawBadge(ImDrawList* d, ImVec2 c, bool gold, float alpha) {
            using namespace ConsoleDesign;
            d->AddCircleFilled(c, S(kBadgeR), Col(gold ? Rgba{0.24f, 0.19f, 0.07f, 1.0f} : Rgba{0.15f, 0.17f, 0.24f, 1.0f}, alpha), 32);
            d->AddCircle(c, S(kBadgeR), Col(gold ? kStarOn : Rgba{0.27f, 0.30f, 0.40f, 1.0f}, alpha), 32, S(gold ? 2.0f : 1.4f));
        }

        void DrawRowFrame(ImDrawList* d, ImVec2 low, ImVec2 high, bool hovered, bool lit, float alpha) {
            using namespace ConsoleDesign;
            const Rgba fill{kRowBg.r + (hovered ? 0.03f : 0.0f), kRowBg.g + (hovered ? 0.035f : 0.0f), kRowBg.b + (hovered ? 0.05f : 0.0f), 1.0f};
            d->AddRectFilled(low, high, Col(fill, alpha), S(kRowRound));
            d->AddRect(low, high, Col(lit ? kCheck : kRowEdge, alpha), S(kRowRound), 0, S(lit ? 2.0f : 1.2f));
        }

        // Pill switch, 52 x 26: off = dark track + white knob left, on = light track + dark knob right.
        void DrawPill(ImDrawList* d, ImVec2 a, ImVec2 b, bool on, float alpha) {
            using namespace ConsoleDesign;
            const float cy = (a.y + b.y) * 0.5f;
            const float r = (b.y - a.y) * 0.5f;
            d->AddRectFilled(a, b, Col(on ? Rgba{0.80f, 0.85f, 0.96f, 1.0f} : Rgba{0.16f, 0.18f, 0.24f, 1.0f}, alpha), r);
            if (!on) d->AddRect(a, b, Col(Rgba{0.36f, 0.40f, 0.52f, 1.0f}, alpha), r, 0, S(1.3f));
            d->AddCircleFilled(ImVec2(on ? b.x - r : a.x + r, cy), r - S(3.5f), Col(on ? Rgba{0.10f, 0.12f, 0.20f, 1.0f} : kKnob, alpha), 24);
        }

        // Short line under a top-level page's name (no subtitle exists in Pages, so the five chip pages get one here).
        std::string PageSubtitle(const std::string& page) {
            if (page == "Movement") return "Walk, speed and more.";
            if (page == "Yourself") return "Your body and how you look.";
            if (page == "Weapons") return "Guns and shooting.";
            if (page == "Items") return "Spawn and change items.";
            if (page == "Whitelist") return "Protection and trusted players.";
            return std::string();
        }

        bool TopLevelPage() {
            return search.empty() && current != Pages::kMain && current != aside && Back() == Pages::kMain;
        }

        // First row of a top-level page: icon, page name, sub text, "UI v" and "2D mode" pills.
        void DrawCategoryRow(ImVec2 low, ImVec2 high, int index) {
            using namespace ConsoleDesign;
            const Entrance entrance = Enter(index);
            if (!entrance.visible) return;
            low.x += entrance.slide;
            high.x += entrance.slide;
            const float alpha = entrance.alpha;
            ImDrawList* d = ImGui::GetWindowDrawList();
            const float cy = (low.y + high.y) * 0.5f;
            ImGui::PushID("console-category");
            DrawRowFrame(d, low, high, false, false, alpha);

            const ImVec2 badge(low.x + S(kBadgeX), cy);
            DrawBadge(d, badge, false, alpha);
            Icon icon = Icon::Grid;
            HeaderIcon(icon);
            DrawIcon(d, icon, badge, S(10.5f), Col(kText, alpha));

            const float textX = low.x + S(kTextX);
            const std::string sub = PageSubtitle(current);
            const float size = S(16.0f);
            if (sub.empty()) {
                Bold(d, ImVec2(textX, cy - size * 0.5f), size, Col(kText, alpha), Pages::Label(current).c_str());
            } else {
                Bold(d, ImVec2(textX, low.y + S(14.0f) - size * 0.5f), size, Col(kText, alpha), Pages::Label(current).c_str());
                d->AddText(ImGui::GetFont(), S(12.5f), ImVec2(textX, low.y + S(34.0f) - S(12.5f) * 0.5f), Col(kTextDim, alpha), sub.c_str());
            }

            const Rgba pillFill{0.10f, 0.12f, 0.18f, 1.0f};
            const Rgba pillLit{0.24f, 0.29f, 0.42f, 1.0f};
            const Rgba pillEdge{0.36f, 0.40f, 0.53f, 1.0f};
            const float h = S(28.0f);
            const float top = cy - h * 0.5f;
            const float label = S(15.0f);

            // "UI v" x 723..785 in the screenshot (row right edge = 893)
            const ImVec2 ua(high.x - S(170.0f), top);
            const ImVec2 ub(high.x - S(108.0f), top + h);
            const bool hasUi = PageExists("Menu Settings");
            bool hovered = false;
            ImGui::PushID("ui");
            if (Flat("pill", ua, ub, pillFill, pillEdge, h * 0.5f, hovered) && hasUi) Open("Menu Settings");
            ImGui::PopID();
            Bold(d, ImVec2(ua.x + S(14.0f), cy - label * 0.5f), label, Col(kText, hasUi ? alpha : alpha * 0.5f), "UI");
            const ImVec2 tri(ub.x - S(16.0f), cy);
            d->AddTriangleFilled(ImVec2(tri.x - S(6.0f), tri.y - S(3.0f)), ImVec2(tri.x + S(6.0f), tri.y - S(3.0f)), ImVec2(tri.x, tri.y + S(4.5f)), Col(kText, hasUi ? alpha : alpha * 0.5f));

            // "2D mode" x 800..882, lit when Follow Hand is off
            const ImVec2 da(high.x - S(93.0f), top);
            const ImVec2 db(high.x - S(11.0f), top + h);
            const bool flat = !Options::docked.On();
            hovered = false;
            ImGui::PushID("2d");
            if (Flat("pill", da, db, flat ? pillLit : pillFill, pillEdge, h * 0.5f, hovered)) Options::docked.Set(Options::docked.On() ? 0.0f : 1.0f);
            ImGui::PopID();
            const float w = TextWidth(label, "2D mode");
            Bold(d, ImVec2((da.x + db.x) * 0.5f - w * 0.5f, cy - label * 0.5f), label, Col(kText, alpha), "2D mode");
            ImGui::PopID();
        }

        // One mod / setting row: star badge, title + description, control on the right.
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
            const bool sliderSwitch = slider && row.mod;  // slider + on/off switch on one row
            const bool chooser = row.Steps() && row.setting->kind == SettingKind::Choice;
            const bool toggle = !row.Steps() && !row.fixed;
            const bool link = !row.Steps() && row.fixed;
            ImGui::PushID(index);

            bool hovered = false;
            const bool pressed = Hit("card", low, high, false, hovered);
            DrawRowFrame(d, low, high, hovered, row.active && link, alpha);
            if (hovered && !row.tooltip.empty()) hoveredTip = row.tooltip;

            // Left badge: star button for mods, a plain icon for pages and settings
            const ImVec2 badge(low.x + S(kBadgeX), cy);
            const bool favourite = row.mod && row.mod->favourite.load();
            DrawBadge(d, badge, favourite, alpha);
            if (row.mod) {
                bool starHover = false;
                const float hit = S(kBadgeR);
                if (Hit("star", ImVec2(badge.x - hit, cy - hit), ImVec2(badge.x + hit, cy + hit), false, starHover)) ToggleFavourite(*row.mod);
                DrawIcon(d, Icon::Star, badge, S(starHover ? 11.5f : 10.5f), Col(favourite ? kStarOn : kText, alpha));
            } else {
                bool onModPage = false;
                for (const Chip& chip : kChips) onModPage = onModPage || Tab() == chip.page;
                DrawIcon(d, row.Steps() ? (onModPage && slider ? Icon::Star : Icon::Gear) : (link ? Icon::Grid : Icon::List), badge, onModPage && slider ? S(10.5f) : S(9.5f), Col(kText, alpha));
            }

            // Right control. rightEdge is where the title must stop.
            float rightEdge = high.x - S(12.0f);
            if (toggle) {
                const ImVec2 a(high.x - S(63.0f), cy - S(13.0f));
                const ImVec2 b(high.x - S(11.0f), cy + S(13.0f));
                DrawPill(d, a, b, row.active, alpha);
                rightEdge = a.x - S(12.0f);
            } else if (slider) {
                Setting& setting = *row.setting;
                const float x0 = low.x + S(kTextX);
                const float x1 = high.x - S(sliderSwitch ? 146.0f : 79.0f);
                const float ty = low.y + S(34.0f);
                ImGui::SetCursorScreenPos(ImVec2(x0 - S(10.0f), ty - S(12.0f)));
                ImGui::InvisibleButton("slide", ImVec2(x1 - x0 + S(20.0f), S(24.0f)));
                if (ImGui::IsItemActive()) {
                    const float t = std::clamp((ImGui::GetIO().MousePos.x - x0) / (x1 - x0), 0.0f, 1.0f);
                    float value = setting.minimum + t * (setting.maximum - setting.minimum);
                    if (setting.step > 0.0f) value = setting.minimum + std::round((value - setting.minimum) / setting.step) * setting.step;
                    setting.Set(value);
                }
                const float span = setting.maximum - setting.minimum;
                const float t = span > 0.0f ? std::clamp((setting.Float() - setting.minimum) / span, 0.0f, 1.0f) : 0.0f;
                const float half = S(2.5f);
                d->AddRectFilled(ImVec2(x0, ty - half), ImVec2(x1, ty + half), Col(kTrack, alpha), half);
                d->AddRectFilled(ImVec2(x0, ty - half), ImVec2(x0 + (x1 - x0) * t, ty + half), Col(kText, alpha), half);
                d->AddCircleFilled(ImVec2(x0 + (x1 - x0) * t, ty), S(ImGui::IsItemActive() ? 10.5f : 9.0f), Col(kKnob, alpha), 24);
                const std::string value = setting.Text();
                const float size = S(16.0f);
                Bold(d, ImVec2(high.x - S(sliderSwitch ? 79.0f : 22.0f) - TextWidth(size, value), ty - size * 0.5f), size, Col(kText, alpha), value.c_str());
                if (sliderSwitch) {
                    const ImVec2 pa(high.x - S(63.0f), cy - S(13.0f));
                    const ImVec2 pb(high.x - S(11.0f), cy + S(13.0f));
                    bool pillHover = false;
                    const bool flip = Hit("switch", ImVec2(pa.x - S(6.0f), pa.y - S(6.0f)), ImVec2(pb.x + S(4.0f), pb.y + S(6.0f)), false, pillHover);
                    DrawPill(d, pa, pb, row.active, alpha);
                    if (flip && row.click) row.click();
                }
            } else if (chooser) {
                Setting& setting = *row.setting;
                const bool repeat = Options::holdRepeat.On();
                const float b = S(30.0f);
                const ImVec2 la(high.x - S(214.0f), cy - b * 0.5f);
                const ImVec2 ra(high.x - S(46.0f), cy - b * 0.5f);
                bool h1 = false, h2 = false;
                ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, repeat);
                const bool less = Hit("less", la, ImVec2(la.x + b, la.y + b), repeat, h1);
                const bool more = Hit("more", ra, ImVec2(ra.x + b, ra.y + b), repeat, h2);
                ImGui::PopItemFlag();
                if (less) setting.Step(-1);
                if (more) setting.Step(1);
                d->AddRectFilled(la, ImVec2(la.x + b, la.y + b), Col(h1 ? kChipActive : kPanelEdge, alpha), S(9.0f));
                d->AddRectFilled(ra, ImVec2(ra.x + b, ra.y + b), Col(h2 ? kChipActive : kPanelEdge, alpha), S(9.0f));
                const float lx = la.x + b * 0.5f, rx = ra.x + b * 0.5f;
                d->AddLine(ImVec2(lx + S(3.5f), cy - S(7.0f)), ImVec2(lx - S(3.5f), cy), Col(kText, alpha), S(2.4f));
                d->AddLine(ImVec2(lx - S(3.5f), cy), ImVec2(lx + S(3.5f), cy + S(7.0f)), Col(kText, alpha), S(2.4f));
                d->AddLine(ImVec2(rx - S(3.5f), cy - S(7.0f)), ImVec2(rx + S(3.5f), cy), Col(kText, alpha), S(2.4f));
                d->AddLine(ImVec2(rx + S(3.5f), cy), ImVec2(rx - S(3.5f), cy + S(7.0f)), Col(kText, alpha), S(2.4f));
                Text(d, ImVec2(la.x + b + S(4.0f), low.y), ImVec2(ra.x - S(4.0f), high.y), setting.Text(), kText, true);
                rightEdge = la.x - S(10.0f);
            } else if (!row.target.empty()) {
                const ImVec2 c(high.x - S(24.0f), cy);
                d->AddLine(ImVec2(c.x - S(4.0f), c.y - S(8.0f)), ImVec2(c.x + S(4.0f), c.y), Col(kTextDim, alpha), S(2.4f));
                d->AddLine(ImVec2(c.x + S(4.0f), c.y), ImVec2(c.x - S(4.0f), c.y + S(8.0f)), Col(kTextDim, alpha), S(2.4f));
                rightEdge = c.x - S(14.0f);
            }

            // Title and description (sliders: title on top, the track sits below it)
            const float textX = low.x + S(kTextX);
            const float room = rightEdge - textX;
            const float size = S(16.0f);
            if (slider) {
                Bold(d, ImVec2(textX, low.y + S(14.0f) - size * 0.5f), size, Col(kText, alpha), row.label.c_str());
            } else if (!row.tooltip.empty() && !chooser) {
                d->PushClipRect(ImVec2(textX, low.y), ImVec2(textX + std::max(room, 1.0f), high.y), true);
                Bold(d, ImVec2(textX, low.y + S(13.0f) - size * 0.5f), size, Col(kText, alpha), row.label.c_str());
                d->PopClipRect();
                TextFit(d, ImVec2(textX, low.y + S(33.0f) - S(12.5f) * 0.5f), S(12.5f), Col(kTextDim, alpha), row.tooltip, room);
            } else {
                d->PushClipRect(ImVec2(textX, low.y), ImVec2(textX + std::max(room, 1.0f), high.y), true);
                Bold(d, ImVec2(textX, cy - size * 0.5f), size, Col(kText, alpha), row.label.c_str());
                d->PopClipRect();
            }

            if (pressed && row.click && !slider && !chooser) row.click();
            ImGui::PopID();
        }

        int sideTab = 0;  // 0 = Enabled, 1 = Favorites

        void DrawSide(ImVec2 pos) {
            using namespace ConsoleDesign;
            std::vector<Mod*> enabled;
            std::vector<Mod*> favourites;
            for (const auto& mod : Registry::Mods()) {
                if (!mod->Shown()) continue;
                if (mod->enabled.load()) enabled.push_back(mod.get());
                if (mod->favourite.load()) favourites.push_back(mod.get());
            }
            const std::vector<Mod*>& list = sideTab == 0 ? enabled : favourites;
            // Height follows the list like in the screenshot: 8 rows = 328 px.
            const float rows = static_cast<float>(std::max<size_t>(list.size(), 2));
            const float height = std::min(kSideListTop + rows * kSideRowPitch + kSideBottomPad, kPanelHeight);

            ImGui::SetNextWindowPos(pos);
            ImGui::SetNextWindowSize(ImVec2(S(kSideWidth), S(height)));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::Begin("Blooded.AC Side", nullptr, kPanelFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();

            ImDrawList* d = ImGui::GetWindowDrawList();
            const ImVec2 origin = ImGui::GetWindowPos();
            const ImVec2 end(origin.x + S(kSideWidth), origin.y + S(height));
            Frame(d, origin, end, S(kRounding));

            // Darker list area under the tabs
            d->AddRectFilled(ImVec2(origin.x + S(3.0f), origin.y + S(kSideListTop)), ImVec2(end.x - S(3.0f), end.y - S(3.0f)),
                             Col(Rgba{0.035f, 0.042f, 0.062f, 1.0f}), S(kRounding - 3.0f), ImDrawFlags_RoundCornersBottom);
            d->AddLine(ImVec2(origin.x + S(3.0f), origin.y + S(kSideListTop)), ImVec2(end.x - S(3.0f), origin.y + S(kSideListTop)), Col(kRowEdge, 0.8f), S(1.2f));

            // Tabs: Enabled x 2..162, Favorites x 166..328 (relative to the panel)
            const char* names[] = {"Enabled", "Favorites"};
            const size_t counts[] = {enabled.size(), favourites.size()};
            const float tabX[] = {2.0f, 166.0f};
            const float tabW = 160.0f;
            const float labelSize = S(17.0f);
            for (int i = 0; i < 2; ++i) {
                const ImVec2 a(origin.x + S(tabX[i]), origin.y + S(kSideTabTop));
                const ImVec2 b(a.x + S(tabW), a.y + S(kSideTabHeight));
                ImGui::PushID(i);
                bool hovered = false;
                if (Hit("tab", a, b, false, hovered)) sideTab = i;
                ImGui::PopID();
                d->AddRectFilled(a, b, Col(sideTab == i ? kChipActive : kRowBg), S(12.0f));
                const std::string number = std::to_string(counts[i]);
                ImFont* font = ImGui::GetFont();
                const float labelWidth = font->CalcTextSizeA(labelSize, FLT_MAX, 0.0f, names[i]).x;
                const float numberText = font->CalcTextSizeA(S(14.0f), FLT_MAX, 0.0f, number.c_str()).x;
                const float badgeWidth = std::max(numberText + S(12.0f), S(20.0f));
                const float start = (a.x + b.x) * 0.5f - (labelWidth + S(8.0f) + badgeWidth) * 0.5f;
                const float cy = (a.y + b.y) * 0.5f;
                d->AddText(font, labelSize, ImVec2(start, cy - labelSize * 0.5f), Col(sideTab == i ? kText : kTextDim), names[i]);
                const ImVec2 na(start + labelWidth + S(8.0f), cy - S(11.0f));
                const ImVec2 nb(na.x + badgeWidth, cy + S(11.0f));
                d->AddRectFilled(na, nb, Col(kText), S(6.0f));
                d->AddText(font, S(14.0f), ImVec2((na.x + nb.x) * 0.5f - numberText * 0.5f, cy - S(7.0f)), Col(kPanelEdge), number.c_str());
            }

            // List: rows every 32 px, first centre 75 px below the top
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + S(kSideListTop + 1.0f)));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, S(6.0f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, V(kTrack, 0.8f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, V(kCheck));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, V(kKnob));
            ImGui::BeginChild("console-side-list", ImVec2(S(kSideWidth), S(height - kSideListTop - 4.0f)), false, ImGuiWindowFlags_NoBackground);
            ImDrawList* cd = ImGui::GetWindowDrawList();
            const float rowSize = S(17.0f);
            for (int i = 0; i < static_cast<int>(list.size()); ++i) {
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const ImVec2 b(a.x + S(kSideWidth - 12.0f), a.y + S(kSideRowPitch));
                ImGui::PushID(i);
                bool hovered = false;
                const bool pressed = Hit("entry", ImVec2(a.x + S(8.0f), a.y), b, false, hovered);
                ImGui::PopID();
                if (hovered) cd->AddRectFilled(ImVec2(a.x + S(8.0f), a.y + S(1.0f)), ImVec2(b.x, b.y - S(1.0f)), Col(kRowBg), S(8.0f));
                const ImVec2 c(a.x + S(25.0f), a.y + S(kSideRowPitch * 0.5f));
                cd->AddCircleFilled(c, S(12.0f), Col(sideTab == 0 ? kCheck : Rgba{0.30f, 0.24f, 0.07f, 1.0f}));
                if (sideTab == 0) DrawTick(cd, c, S(5.5f), Col(kText));
                else DrawIcon(cd, Icon::Star, c, S(7.0f), Col(kStarOn));
                TextFit(cd, ImVec2(a.x + S(53.0f), c.y - rowSize * 0.5f), rowSize, Col(kText), list[i]->name, b.x - a.x - S(60.0f));
                if (pressed && !list[i]->category.empty() && PageExists(list[i]->category)) {
                    search.clear();
                    typing = Typing::None;
                    Open(list[i]->category);
                }
                ImGui::SetCursorScreenPos(a);
                ImGui::Dummy(ImVec2(S(kSideWidth - 12.0f), S(kSideRowPitch)));
            }
            if (list.empty()) ImGui::TextDisabled("   %s", sideTab == 0 ? "Nothing enabled" : "No favorites yet");
            ImGui::EndChild();
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(2);
            ImGui::End();
        }

        void Draw(float screenWidth) {
            using namespace ConsoleDesign;
            const float total = S(kRailOverhang + kPanelWidth + kGap + kSideWidth);
            const float startX = std::max((screenWidth - total) * 0.5f, 0.0f);
            ImGui::SetNextWindowPos(ImVec2(startX, 10.0f));
            ImGui::SetNextWindowSize(ImVec2(S(kRailOverhang + kPanelWidth), S(kPanelHeight)));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::Begin("Blooded.AC", nullptr, kPanelFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();

            ImDrawList* d = ImGui::GetWindowDrawList();
            const ImVec2 origin = ImGui::GetWindowPos();
            const ImVec2 panelLow(origin.x + S(kRailOverhang), origin.y);
            const ImVec2 end(origin.x + ImGui::GetWindowWidth(), origin.y + ImGui::GetWindowHeight());

            DrawRail(origin);  // behind the panel: the panel's frame covers the rail's right edge
            Frame(d, panelLow, end, S(kRounding));

            const float left = panelLow.x + S(kInset);
            const float right = end.x - S(kInset);
            DrawSearch(ImVec2(panelLow.x + S(13.0f), origin.y + S(12.0f)), ImVec2(end.x - S(13.0f), origin.y + S(52.0f)));
            DrawChips(origin.y + S(66.0f), left, right);
            DrawHeaderBar(ImVec2(left, origin.y + S(110.0f)), ImVec2(right, origin.y + S(148.0f)));
            const float y = origin.y + S(161.0f);

            // Rows: the category row first (top-level pages only), then one row per entry
            ImGui::SetCursorScreenPos(ImVec2(left, y));
            // The child is wider than the rows: the thin scrollbar sits in the right margin and never shifts the rows.
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));  // row pitch comes from kRowPitch only
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, S(6.0f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, V(kTrack, 0.8f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, V(kCheck));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, V(kKnob));
            ImGui::BeginChild("console-rows", ImVec2(right - left + S(12.0f), end.y - y - S(14.0f)), false, ImGuiWindowFlags_NoBackground);
            std::vector<Row> rows = CurrentRows();  // same rows as the Classic layouts
            const float rowWidth = right - left;
            int slot = 0;
            if (TopLevelPage()) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                DrawCategoryRow(at, ImVec2(at.x + rowWidth, at.y + S(kCategoryH)), slot++);
                ImGui::SetCursorScreenPos(at);
                ImGui::Dummy(ImVec2(rowWidth, S(kCategoryH + kCategoryGap)));
            }
            for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                DrawModRow(rows[i], std::min(slot++, 12), at, ImVec2(at.x + rowWidth, at.y + S(kRowH)));
                ImGui::SetCursorScreenPos(at);
                ImGui::Dummy(ImVec2(rowWidth, S(kRowPitch)));
            }
            if (rows.empty()) ImGui::TextDisabled("Nothing here yet");
            ImGui::EndChild();
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(3);

            // The tip line only takes space while it has something to say (hover text, search, name entry)
            if (!hoveredTip.empty() || typing != Typing::None) {
                d->AddRectFilled(ImVec2(panelLow.x + S(6.0f), end.y - S(46.0f)), ImVec2(end.x - S(6.0f), end.y - S(6.0f)), Col(kPanelBg), S(kRounding - 4.0f), ImDrawFlags_RoundCornersBottom);
            }
            DrawTip(ImVec2(left, end.y - S(40.0f)), ImVec2(right, end.y - S(8.0f)));
            ImGui::End();

            DrawSide(ImVec2(startX + S(kRailOverhang + kPanelWidth + kGap), 10.0f));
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
