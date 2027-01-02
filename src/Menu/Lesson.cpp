#include "Lesson.hpp"

#include "Categories.hpp"
#include "Core.hpp"
#include "Pages.hpp"

#include <algorithm>
#include <memory>

namespace BloodedVR::Lesson {
    namespace {
        using HandMenu::Mark;
        using HandMenu::Spot;

        constexpr const char* kFly = "Joystick Fly";
        const std::string kMenuSettings = "Menu Settings";
        const std::string kMoveSettings = "Movement Settings";

        Mod* Fly() {
            static Mod* const fly = [] {
                const auto& mods = Registry::Mods();
                const auto found = std::find_if(mods.begin(), mods.end(), [](const auto& mod) { return mod->name == kFly; });
                return found == mods.end() ? nullptr : found->get();
            }();
            return fly;
        }

        bool Flies() { return Fly() && Fly()->available.load(); }
        bool Flying() { return Flies() && Fly()->enabled.load(); }

        int Favourites() {
            const auto& mods = Registry::Mods();
            return static_cast<int>(std::count_if(mods.begin(), mods.end(), [](const auto& mod) { return mod->favourite.load(); }));
        }

        std::string Hand(bool menu) { return Options::rightHanded.On() == menu ? "right" : "left"; }

        std::function<bool()> On(const std::string& page) {
            return [page] { return HandMenu::Look().page == page; };
        }

        std::function<void()> Open(const std::string& page) {
            return [page] { HandMenu::Show(page); };
        }

        Step Tour(const std::string& page, const std::string& words) { return {words, {}, {}, Open(page)}; }

        template <typename Value>
        Step Change(const std::string& words, Mark mark, Value value, const std::string& page) {
            const auto before = std::make_shared<decltype(value())>();
            return {words, std::move(mark), [=] { return value() != *before; }, [=] {
                        HandMenu::Show(page);
                        *before = value();
                    }};
        }

        void Opening(std::vector<Step>& steps) {
            const bool front = Options::placement.Int() == 1;
            steps.push_back({"Hello welcome to Blooded.AC I am Blood Bot and I will teach you how the menu works", {}, {}, {}, false});
            steps.push_back({"You can read along on this panel. Skip goes to the next step, and Stop ends the lesson.", {}, {}, {}, false});
            steps.push_back({"Let's open the menu. " + std::string(Options::toggleMenu.On() ? "Press" : "Hold") + " the " + MenuButton() + ".", {}, [] { return HandMenu::Look().open; }, {}, false});
            steps.push_back({front ? "This is the menu. It floats in front of you. You touch it with the little balls on your hands."
                                   : "This is the menu. It sits on your " + Hand(true) + " hand. You touch it with the little ball on your " + Hand(false) + " hand.",
                             {}, {}, Open(Category::kItems)});
        }

        void Walking(std::vector<Step>& steps) {
            steps.push_back({"On the left side are the tabs. Every tab has its own kind of mods. Touch the one that glows, Movement.", {Spot::Page, Category::kMovement}, On(Category::kMovement)});
            steps.push_back({"On the right side is the list. A row with a little arrow opens a new page. Touch Flying.", {Spot::Page, Category::kFlying}, On(Category::kFlying)});
            if (Flies()) {
                const Mark fly{Spot::Row, Category::kFlying, kFly};
                steps.push_back({"A row with a switch is a mod. Touch Joystick Fly to turn it on.", fly, Flying});
                steps.push_back({"Now it is on, and the text at the bottom says what it does. Fly with your left stick. Your right stick goes up and down. Try it!", {}, {}, {}, true, 9.0});
                steps.push_back({"Good flying! Touch Joystick Fly again to turn it off.", fly, [] { return !Flying(); }});
            }
            steps.push_back({"The arrow in the top left corner brings you one page back. Touch it.", {Spot::Back}, [] { return HandMenu::Look().page != Category::kFlying; }, Open(Category::kFlying)});
        }

        void Tuning(std::vector<Step>& steps) {
            steps.push_back({"Most pages have a Settings row for their mods. Open it, it is at the end of this list.", {Spot::Row, Category::kMovement, "Settings"}, On(kMoveSettings), Open(Category::kMovement)});
            steps.push_back(Change("Here you change how the mods work. Touch the right arrow next to Fly Speed. You can hold it too.", {Spot::Row, kMoveSettings, Options::flySpeed.label}, [] { return Options::flySpeed.Int(); }, kMoveSettings));
            steps.push_back(Change("This list is longer than one page. The arrows at the bottom right show the rest. Touch the right one.", {Spot::Sheets}, [] { return HandMenu::Look().sheet; }, kMoveSettings));
            steps.push_back(Change("There are more tabs too. Touch the arrow that points down, under the tabs.", {Spot::MoreTabs}, [] { return HandMenu::Look().tabSheet; }, kMoveSettings));
        }

        void Finding(std::vector<Step>& steps) {
            steps.push_back({"Can't find something? Touch the magnifying glass.", {Spot::Glass}, [] { return HandMenu::Look().typing; }});
            steps.push_back({"Type a word, for example, fly. Then touch Done.", {Spot::Done}, [] {
                                 const HandMenu::Screen screen = HandMenu::Look();
                                 return !screen.typing && !screen.query.empty();
                             }});
            steps.push_back({"There it is! The search finds mods, settings, items and themes."});
            steps.push_back(Change("Do you like a mod? Make it a favorite. Hold the grip of your " + Hand(true) + " hand and touch " + kFly + ".", {Spot::Row, Category::kFlying, kFly}, Favourites, Category::kFlying));
            steps.push_back({"The star keeps all your favorites in one place. Touch it.", {Spot::Star}, On(Pages::kFavourites)});
            steps.push_back({"The check mark shows every mod that is on. Touch it.", {Spot::Enabled}, On(Pages::kEnabled)});
            steps.push_back({"If something feels weird, look here first and turn off what you don't need."});
        }

        void Styling(std::vector<Step>& steps) {
            steps.push_back({"The gear opens the settings. Touch it.", {Spot::Gear}, On(Pages::kSettings)});
            steps.push_back(Change("Now open Themes and pick the look you like best.", {Spot::Page, Pages::kThemes}, [] { return Options::theme.Int(); }, Pages::kSettings));
            steps.push_back(Tour(kMenuSettings, "In Menu Settings you can move the menu, make it bigger, or let it float in front of you. You can pick another button for it too. Panel Design switches the laser panel between Classic and Console."));
            steps.push_back({"The power button leaves the room you are in. You have to touch it twice, so it can't happen by accident.", {Spot::Power}});
        }

        void Touring(std::vector<Step>& steps) {
            steps.push_back(Tour(Category::kTeleport, "Let me show you some tabs. Teleport brings you to other players, and to places you saved."));
            steps.push_back(Tour(Category::kItems, "Items spawns almost everything in the game. You can change the color and size, and save your own kits."));
            steps.push_back(Tour(Category::kWeapons, "Weapons has powers, jutsus, and mods for the weapon in your hand."));
            steps.push_back(Tour(Category::kFun, "Fun has emotes, instruments, and the sound board. Everybody hears those sounds through your mic."));
            steps.push_back(Tour(Category::kRoom, "Room joins codes for you. Join Menu Code brings you to other people who use this menu."));
            steps.push_back(Tour(Category::kBloodBot, "And this tab is me! Turn me on and say, Blood Bot, spawn a banana. Other players can ask me for things too."));
            steps.push_back(Tour(Category::kOnline, "Online shows who else has this menu. The owner always wears a crown."));
            steps.push_back({"Sometimes the owner plays an event, like a concert. If you are in the owner's room, your mods pause until it is over."});
            steps.push_back(Tour(Category::kPlugins, "Plugins are mods that other people made. Only use them if you trust the person who made them."));
        }

        void Ending(std::vector<Step>& steps) {
            steps.push_back({"If you see N/A behind a mod, it does not work in your version of the game."});
            steps.push_back({"When a new version comes out, the menu locks itself. Close the game, open the BloodedVR Launcher, and press Update."});
            steps.push_back({"One more thing. Be nice! Don't use mods to ruin the game for other people."});
            steps.push_back(Tour(Pages::kSettings, "That was everything! If you want to hear it again, touch Start Tutorial here in the settings. Have fun!"));
        }
    }

    std::string MenuButton() {
        constexpr const char* buttons[] = {"Y button on your left controller", "X button on your left controller", "B button on your right controller", "A button on your right controller"};
        return buttons[std::clamp(Options::menuButton.Int(), 0, 3)];
    }

    std::vector<Step> Steps() {
        std::vector<Step> steps;
        for (const auto part : {Opening, Walking, Tuning, Finding, Styling, Touring, Ending}) part(steps);
        return steps;
    }
}
