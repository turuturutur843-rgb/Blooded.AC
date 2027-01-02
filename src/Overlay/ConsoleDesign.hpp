#pragma once

// "Console" panel design: flat navy panel, icon rail on the left, search bar,
// category chips, mod rows (star + title + description + toggle/slider) and an
// Enabled / Favorites side panel on the right.
// Colours and sizes come from the reference mock-up. Sizes of rows, badges and pills
// live in XrMenuBridge.cpp (namespace Console).

namespace BloodedVR::ConsoleDesign {
    struct Rgba {
        float r, g, b, a;
    };

    inline constexpr int kClassic = 0;
    inline constexpr int kConsole = 1;

    // Colours
    inline constexpr Rgba kPanelBg{0.047f, 0.055f, 0.086f, 0.97f};
    inline constexpr Rgba kPanelEdge{0.02f, 0.02f, 0.03f, 1.0f};
    inline constexpr Rgba kRowBg{0.090f, 0.100f, 0.150f, 1.0f};
    inline constexpr Rgba kRowEdge{0.17f, 0.19f, 0.26f, 1.0f};
    inline constexpr Rgba kChipActive{0.20f, 0.24f, 0.35f, 1.0f};
    inline constexpr Rgba kHeaderBar{0.24f, 0.29f, 0.42f, 1.0f};
    inline constexpr Rgba kText{0.94f, 0.95f, 0.98f, 1.0f};
    inline constexpr Rgba kTextDim{0.62f, 0.66f, 0.76f, 1.0f};
    inline constexpr Rgba kTrack{0.24f, 0.27f, 0.36f, 1.0f};
    inline constexpr Rgba kKnob{0.93f, 0.94f, 0.97f, 1.0f};
    inline constexpr Rgba kStarOn{0.98f, 0.78f, 0.16f, 1.0f};
    inline constexpr Rgba kCheck{0.42f, 0.50f, 0.74f, 1.0f};

    // Layout. All sizes below are in the reference screenshot's pixels (1280 wide);
    // S() scales them to the overlay. Measured from the screenshot:
    //   rail      x 98..158,  y 178..598   (sticks out 57 px left of the main panel)
    //   panel     x 155..913, y 58..660    (758 x 602)
    //   side      x 920..1252, y 58..386   (332 wide, height follows the list)
    inline constexpr float kScale = 1.08f;
    inline constexpr float S(float v) { return v * kScale; }

    inline constexpr float kRailOverhang = 57.0f;  // rail part left of the main panel
    inline constexpr float kRailWidth = 60.0f;
    inline constexpr float kRailTop = 120.0f;      // relative to panel top
    inline constexpr float kRailHeight = 420.0f;
    inline constexpr float kPanelWidth = 758.0f;
    inline constexpr float kPanelHeight = 602.0f;
    inline constexpr float kGap = 7.0f;
    inline constexpr float kSideWidth = 332.0f;
    inline constexpr float kSideTabTop = 6.0f;
    inline constexpr float kSideTabHeight = 44.0f;
    inline constexpr float kSideListTop = 55.0f;
    inline constexpr float kSideRowPitch = 32.0f;
    inline constexpr float kSideBottomPad = 17.0f;
    inline constexpr float kRounding = 18.0f;
    inline constexpr float kInset = 20.0f;         // panel edge to content

}
