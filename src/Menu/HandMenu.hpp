#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace BloodedVR::HandMenu {
    struct Buttons {
        bool menu = false;
        bool menuGrip = false;
    };

    enum class Spot { None, Back, Star, Enabled, Gear, Glass, Power, Sheets, MoreTabs, Page, Row, Done };

    struct Mark {
        Spot spot = Spot::None;
        std::string page;
        std::string row;
    };

    struct Choice {
        std::string label;
        bool strong = false;
        std::function<void()> press;
    };

    struct Card {
        std::string title;
        std::string count;
        std::string text;
        float progress = 0.0f;
        float voice = 0.0f;
        Mark mark;
        std::vector<Choice> choices;
    };

    struct Screen {
        bool open = false;
        bool typing = false;
        std::string page;
        std::string query;
        int sheet = 0;
        int tabSheet = 0;
    };

    void Tick(const Buttons& buttons);
    void Close();
    bool IsOpen();
    Screen Look();
    void Show(const std::string& page);
    void Teach(std::optional<Card> card);
}
