#pragma once

// "Console" panel design: flat navy panel, icon rail on the left, search bar,
// category chips, mod rows (star + title + description + toggle/slider) and an
// Enabled / Favorites side panel on the right.
// Colours and sizes come from the reference mock-up. Checkpoint 1 only defines
// them; later checkpoints draw with them.

namespace BloodedVR::ConsoleDesign {
    struct Rgba {
        float r, g, b, a;
    };

    inline constexpr int kClassic = 0;
    inline constexpr int kConsole = 1;

    // Colours
    inline constexpr Rgba kPanelBg{0.047f, 0.055f, 0.086f, 0.97f};
    inline constexpr Rgba kPanelEdge{0.02f, 0.02f, 0.03f, 1.0f};
    inline constexpr Rgba kRowBg{0.078f, 0.090f, 0.133f, 1.0f};
    inline constexpr Rgba kRowEdge{0.17f, 0.19f, 0.26f, 1.0f};
    inline constexpr Rgba kChipActive{0.19f, 0.23f, 0.34f, 1.0f};
    inline constexpr Rgba kHeaderBar{0.24f, 0.29f, 0.42f, 1.0f};
    inline constexpr Rgba kText{0.94f, 0.95f, 0.98f, 1.0f};
    inline constexpr Rgba kTextDim{0.62f, 0.66f, 0.76f, 1.0f};
    inline constexpr Rgba kTrack{0.24f, 0.27f, 0.36f, 1.0f};
    inline constexpr Rgba kKnob{0.93f, 0.94f, 0.97f, 1.0f};
    inline constexpr Rgba kStarOn{0.98f, 0.78f, 0.16f, 1.0f};
    inline constexpr Rgba kCheck{0.42f, 0.50f, 0.74f, 1.0f};

    // Layout (pixels, same space as the Laser Panel window)
    inline constexpr float kPanelWidth = 900.0f;  // main panel; overlay is 1280 wide
    inline constexpr float kGap = 12.0f;
    inline constexpr float kSideHeight = 520.0f;
    inline constexpr float kRailWidth = 84.0f;
    inline constexpr float kSideWidth = 330.0f;
    inline constexpr float kSearchHeight = 54.0f;
    inline constexpr float kChipHeight = 48.0f;
    inline constexpr float kHeaderHeight = 50.0f;
    inline constexpr float kRowHeight = 72.0f;
    inline constexpr float kRowGap = 8.0f;
    inline constexpr float kRounding = 16.0f;
}
