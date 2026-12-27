#include "XrMenuBridge.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <vector>

#include <imgui.h>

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
        const float now = static_cast<float>(ImGui::GetTime());
        if (hovered || active) {
            const float glow = 0.12f + 0.10f * (0.5f + 0.5f * std::sin(now * 5.5f));
            for (int layer = 3; layer >= 1; --layer) {
                const float pad = static_cast<float>(layer) * 2.0f;
                draw->AddRect(ImVec2(a.x - pad, a.y - pad), ImVec2(b.x + pad, b.y + pad),
                              ImGui::GetColorU32(Alpha(ImVec4(1.0f, 0.08f, 0.18f, 1.0f), glow / layer * alpha)), round + pad, 0, 2.0f);
            }
        }
        draw->AddRectFilledMultiColor(a, b, ImGui::GetColorU32(Alpha(upper, alpha)), ImGui::GetColorU32(Alpha(upper, alpha)),
                                      ImGui::GetColorU32(Alpha(lower, alpha)), ImGui::GetColorU32(Alpha(lower, alpha)));
        if (hovered || active) {
            const float sweep = std::fmod(now * (active ? 0.48f : 0.32f), 1.6f) - 0.3f;
            const float x = a.x + (b.x - a.x) * sweep;
            draw->PushClipRect(a, b, true);
            draw->AddLine(ImVec2(x, a.y + 3.0f), ImVec2(x + (b.y - a.y) * 0.65f, b.y - 3.0f),
                          ImGui::GetColorU32(Alpha(ImVec4(1.0f, 0.78f, 0.82f, 1.0f), 0.28f * alpha)), 3.0f);
            draw->PopClipRect();
        }
        draw->AddRect(a, b, ImGui::GetColorU32(Alpha(active ? ImVec4(1.0f, 0.48f, 0.54f, 0.95f) : look.accent, (hovered ? 0.98f : 0.42f) * alpha)), round, 0, hovered || active ? 2.2f : 1.0f);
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
        draw->PushClipRect(low, high, true);
        const float now = static_cast<float>(ImGui::GetTime());
        const float inset = std::max(Options::rounding.Float(), 8.0f);
        draw->AddRectFilledMultiColor(ImVec2(low.x + inset, low.y + inset), ImVec2(high.x - inset, high.y - inset),
                                      ImGui::GetColorU32(Alpha(top, Options::opacity.Float())), ImGui::GetColorU32(Alpha(top, Options::opacity.Float())),
                                      ImGui::GetColorU32(Alpha(bottom, Options::opacity.Float())), ImGui::GetColorU32(Alpha(bottom, Options::opacity.Float())));
        for (int i = 0; i < 13; ++i) {
            const float seed = static_cast<float>(i);
            const float x = low.x + 28.0f + std::fmod(seed * 83.0f + now * (10.0f + std::fmod(seed, 4.0f) * 3.0f), std::max(high.x - low.x - 56.0f, 1.0f));
            const float y = low.y + 35.0f + std::fmod(seed * 137.0f + now * (17.0f + std::fmod(seed, 3.0f) * 5.0f), std::max(high.y - low.y - 70.0f, 1.0f));
            const float pulse = 0.18f + 0.22f * (0.5f + 0.5f * std::sin(now * 2.1f + seed * 1.7f));
            const float radius = 1.5f + 1.6f * (0.5f + 0.5f * std::sin(now * 1.4f + seed));
            draw->AddCircleFilled(ImVec2(x, y), radius * 2.8f, ImGui::GetColorU32(ImVec4(1.0f, 0.025f, 0.12f, pulse * 0.16f)), 12);
            draw->AddCircleFilled(ImVec2(x, y), radius, ImGui::GetColorU32(ImVec4(1.0f, 0.30f, 0.38f, pulse)), 10);
        }
        const float beam = std::fmod(now * 0.22f, 1.7f) - 0.35f;
        const float beamX = low.x + (high.x - low.x) * beam;
        draw->AddLine(ImVec2(beamX, low.y + 12.0f), ImVec2(beamX + 210.0f, high.y - 12.0f),
                      ImGui::GetColorU32(ImVec4(1.0f, 0.06f, 0.16f, 0.055f)), 42.0f);
        const float pulse = 0.72f + 0.18f * std::sin(static_cast<float>(ImGui::GetTime()) * 2.4f);
        draw->AddRect(ImVec2(low.x + 1.0f, low.y + 1.0f), ImVec2(high.x - 1.0f, high.y - 1.0f),
                      ImGui::GetColorU32(Alpha(look.accent, pulse)), Options::rounding.Float(), 0, 2.2f);
        draw->AddRectFilledMultiColor(ImVec2(low.x + 18.0f, low.y + 3.0f), ImVec2(high.x - 18.0f, low.y + 8.0f),
                                      ImGui::GetColorU32(ImVec4(1.0f, 0.16f, 0.25f, 0.95f)),
                                      ImGui::GetColorU32(ImVec4(1.0f, 0.42f, 0.48f, 0.75f)),
                                      ImGui::GetColorU32(ImVec4(0.48f, 0.012f, 0.07f, 0.12f)),
                                      ImGui::GetColorU32(ImVec4(0.48f, 0.012f, 0.07f, 0.12f)));
        const float shimmer = std::fmod(now * 0.42f, 1.5f) - 0.25f;
        const float shimmerX = low.x + (high.x - low.x) * shimmer;
        draw->AddLine(ImVec2(shimmerX, low.y + 10.0f), ImVec2(shimmerX + 120.0f, low.y + 10.0f),
                      ImGui::GetColorU32(ImVec4(1.0f, 0.72f, 0.78f, 0.72f)), 2.0f);
        draw->PopClipRect();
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
        if (toasts.empty()) return;

        ImDrawList* draw = ImGui::GetForegroundDrawList();
        const double now = Runtime::Now();
        const float life = Options::notificationTime.Float();
        const float centreX = width * 0.5f;
        const float centreY = kMenuHeight * 0.5f;
        int slot = 0;

        for (auto toast = toasts.rbegin(); toast != toasts.rend() && slot < 3; ++toast, ++slot) {
            const float age = static_cast<float>(now - toast->created);
            const float enter = std::clamp(age / 0.32f, 0.0f, 1.0f);
            const float leave = std::clamp((life - age) / 0.42f, 0.0f, 1.0f);
            const float alpha = std::clamp(std::min(enter, leave), 0.0f, 1.0f);
            if (alpha <= 0.001f) continue;

            const float eased = 1.0f - std::pow(1.0f - enter, 3.0f);
            const float overshoot = 1.0f + 0.075f * std::sin(eased * kPi) * (1.0f - eased);
            const float scale = (0.84f + 0.16f * eased) * overshoot;
            const float slide = (1.0f - eased) * 72.0f - (1.0f - leave) * 24.0f;
            const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(now) * 5.2f + slot * 0.8f);
            const bool enabled = toast->title == "Enabled";
            const bool disabled = toast->title == "Disabled";
            const ImVec4 glow = enabled ? ImVec4(1.0f, 0.12f, 0.22f, 1.0f)
                                        : disabled ? ImVec4(0.82f, 0.20f, 0.28f, 1.0f) : look.accent;
            const float cardWidth = 520.0f;
            const float cardHeight = 126.0f;
            const float top = centreY - cardHeight * 0.5f + slide - slot * 148.0f;
            const ImVec2 centre(centreX, top + cardHeight * 0.5f);
            const ImVec2 half(cardWidth * 0.5f * scale, cardHeight * 0.5f * scale);
            const ImVec2 a(centre.x - half.x, centre.y - half.y);
            const ImVec2 b(centre.x + half.x, centre.y + half.y);
            const float rounding = 22.0f * scale;

            for (int layer = 3; layer >= 1; --layer) {
                const float pad = static_cast<float>(layer) * 7.0f;
                draw->AddRect(ImVec2(a.x - pad, a.y - pad), ImVec2(b.x + pad, b.y + pad),
                              ImGui::GetColorU32(Alpha(glow, alpha * (0.075f + pulse * 0.035f))), rounding + pad, 0, 4.0f);
            }

            draw->AddRectFilledMultiColor(a, b,
                ImGui::GetColorU32(Alpha(Mix(look.second, glow, 0.28f), 0.97f * alpha)),
                ImGui::GetColorU32(Alpha(Mix(look.second, ImVec4(0.20f, 0.012f, 0.035f, 1.0f), 0.42f), 0.97f * alpha)),
                ImGui::GetColorU32(Alpha(Mix(look.second, ImVec4(0.012f, 0.003f, 0.009f, 1.0f), 0.32f), 0.97f * alpha)),
                ImGui::GetColorU32(Alpha(Mix(look.second, glow, 0.12f), 0.97f * alpha)));
            draw->AddRect(a, b, ImGui::GetColorU32(Alpha(glow, alpha * (0.72f + pulse * 0.28f))), rounding, 0, 2.4f * scale);

            const float iconRadius = 30.0f * scale;
            const ImVec2 icon(centre.x - 205.0f * scale, centre.y);
            draw->AddCircleFilled(icon, iconRadius + 5.0f * scale, ImGui::GetColorU32(Alpha(glow, alpha * 0.18f)), 48);
            draw->AddCircleFilled(icon, iconRadius, ImGui::GetColorU32(Alpha(Mix(look.second, glow, 0.68f), alpha)), 48);
            draw->AddCircle(icon, iconRadius + 8.0f * scale, ImGui::GetColorU32(Alpha(glow, alpha * 0.7f)), 48, 2.0f * scale);

            if (enabled || disabled) {
                const ImU32 mark = ImGui::GetColorU32(Alpha(ImVec4(1.0f, 0.96f, 0.97f, 1.0f), alpha));
                if (enabled) {
                    draw->AddLine(ImVec2(icon.x - 12.0f * scale, icon.y + 1.0f * scale), ImVec2(icon.x - 3.0f * scale, icon.y + 10.0f * scale), mark, 5.0f * scale);
                    draw->AddLine(ImVec2(icon.x - 3.0f * scale, icon.y + 10.0f * scale), ImVec2(icon.x + 15.0f * scale, icon.y - 12.0f * scale), mark, 5.0f * scale);
                } else {
                    draw->AddLine(ImVec2(icon.x - 11.0f * scale, icon.y - 11.0f * scale), ImVec2(icon.x + 11.0f * scale, icon.y + 11.0f * scale), mark, 5.0f * scale);
                    draw->AddLine(ImVec2(icon.x + 11.0f * scale, icon.y - 11.0f * scale), ImVec2(icon.x - 11.0f * scale, icon.y + 11.0f * scale), mark, 5.0f * scale);
                }
            } else {
                draw->AddCircle(icon, 11.0f * scale, ImGui::GetColorU32(Alpha(look.text, alpha)), 32, 3.0f * scale);
                draw->AddCircleFilled(ImVec2(icon.x + 12.0f * scale, icon.y - 12.0f * scale), 3.0f * scale, ImGui::GetColorU32(Alpha(look.text, alpha)));
            }

            const float ringStart = -kPi * 0.5f;
            const float ringEnd = ringStart + 2.0f * kPi * std::clamp(age / life, 0.0f, 1.0f);
            draw->PathArcTo(icon, iconRadius + 13.0f * scale, ringStart, std::max(ringStart + 0.01f, ringEnd), 48);
            draw->PathStroke(ImGui::GetColorU32(Alpha(ImVec4(1.0f, 0.42f, 0.48f, 1.0f), alpha * 0.95f)), false, 3.0f * scale);

            const std::string headline = enabled ? toast->message + " ENABLED" : disabled ? toast->message + " DISABLED" : toast->title;
            const std::string detail = enabled ? "Feature activated" : disabled ? "Feature deactivated" : toast->message;
            const ImVec2 headlineSize = ImGui::CalcTextSize(headline.c_str());
            const ImVec2 detailSize = ImGui::CalcTextSize(detail.c_str());
            const float textX = icon.x + 58.0f * scale;
            const float textY = centre.y - (detail.empty() ? headlineSize.y : (headlineSize.y + detailSize.y + 8.0f) * 0.5f);
            draw->AddText(nullptr, 31.0f * scale, ImVec2(textX, textY), ImGui::GetColorU32(Alpha(look.text, alpha)), headline.c_str());
            if (!detail.empty()) {
                draw->AddText(nullptr, 21.0f * scale, ImVec2(textX, textY + headlineSize.y + 8.0f * scale),
                              ImGui::GetColorU32(Alpha(Mix(look.text, glow, 0.42f), alpha * 0.92f)), detail.c_str());
            }

            const float sweep = std::fmod(static_cast<float>(now) * 0.72f, 1.35f) - 0.18f;
            const float sweepX = a.x + (b.x - a.x) * sweep;
            draw->PushClipRect(a, b, true);
            draw->AddLine(ImVec2(sweepX, a.y + 5.0f), ImVec2(sweepX + 58.0f * scale, b.y - 5.0f),
                          ImGui::GetColorU32(Alpha(ImVec4(1.0f, 0.72f, 0.76f, 1.0f), alpha * 0.24f)), 4.0f * scale);
            for (int spark = 0; spark < 7; ++spark) {
                const float phase = static_cast<float>(now) * 2.2f + spark * 1.71f + slot;
                const float sx = centre.x + std::cos(phase) * (cardWidth * 0.48f);
                const float sy = centre.y + std::sin(phase * 1.3f) * (cardHeight * 0.38f);
                const float radius = (1.5f + pulse * 2.0f) * scale;
                draw->AddCircleFilled(ImVec2(sx, sy), radius, ImGui::GetColorU32(Alpha(ImVec4(1.0f, 0.48f, 0.55f, 1.0f), alpha * 0.8f)), 8);
            }
            draw->PopClipRect();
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
        const float back = 1.0f - 2.9f * inverse * inverse * inverse + 1.9f * inverse * inverse;
        const float eased = open ? back : progress * progress * (3.0f - 2.0f * progress);
        const float alpha = progress * progress * (3.0f - 2.0f * progress);
        const float scale = std::max(eased, 0.015f);
        const float settle = 1.0f + 0.012f * std::sin(progress * kPi * 5.0f) * (1.0f - progress);
        return {true, scale * settle, scale * settle, alpha};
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
        if (Options::layout.Int() == 1) DrawSidebarLayout(width);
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
