#include <android/log.h>
#include <jni.h>

#include <BNM/Loading.hpp>

#include "Core.hpp"
#include "Game.hpp"
#include "Arms.hpp"
#include "CarCrowd.hpp"
#include "Guard.hpp"
#include "Message.hpp"
#include "Missiles.hpp"
#include "MonsterGrab.hpp"
#include "RoomHost.hpp"
#include "Tutorial.hpp"
#include "Experimental.hpp"
#include "ModelExport.hpp"
#include "Giveaway.hpp"
#include "HandMenu.hpp"
#include "Kits.hpp"
#include "Labels.hpp"
#include "Loot.hpp"
#include "MenuUsers.hpp"
#include "MenuState.hpp"
#include "Mods.hpp"
#include "CarMode.hpp"
#include "Concert.hpp"
#include "Royale.hpp"
#include "EndlessGuns.hpp"
#include "Holding.hpp"
#include "ItemLock.hpp"
#include "Jutsus.hpp"
#include "Prop.hpp"
#include "RedBlue.hpp"
#include "Swarm.hpp"
#include "WaterPump.hpp"
#include "AirStrike.hpp"
#include "WorldExploits.hpp"
#include "BlackHole.hpp"
#include "Builder.hpp"
#include "BurgerBot.hpp"
#include "Domain.hpp"
#include "Dumper.hpp"
#include "Emotes.hpp"
#include "HollowPurple.hpp"
#include "ItemMods.hpp"
#include "Inventions.hpp"
#include "Music.hpp"
#include "RockPrinter.hpp"
#include "NameList.hpp"
#include "Plugins.hpp"
#include "QuickWheel.hpp"
#include "Room.hpp"
#include "Protection.hpp"
#include "Prefabs.hpp"
#include "Socket.hpp"
#include "Online.hpp"
#include "SpawnGuard.hpp"
#include "Travel.hpp"
#include "Weapons.hpp"
#include "Wings.hpp"
#include "Sound.hpp"
#include "Speech.hpp"
#include "XrControllerState.hpp"
#include "XrHook.hpp"

namespace {
    using namespace BloodedVR;

    void (*oldUpdate)(Game::Player*, void*) = nullptr;
    bool configLoaded = false;
    bool banCleared = false;
    int previousMenuStyle = -1;
    HandMenu::Buttons handButtons;

    bool UsesHandMenu() { return Options::menuStyle.Int() == 0; }

    bool Playable(Game::Player* instance) {
        const auto alive = [](auto* object) { return object && object->Alive(); };
        return alive(instance) && alive(instance->Rigid()) && alive(instance->Head()) && alive(instance->Body()) &&
               alive(instance->LeftHand()) && alive(instance->RightHand());
    }

    void ShareInput() {
        Game::Input& input = Game::input;
        input.Read(MenuState::cursorOnPanel.load());
        bool Game::Buttons::*buttons[] = {&Game::Buttons::y, &Game::Buttons::x, &Game::Buttons::b, &Game::Buttons::a};
        const auto menuButton = buttons[Options::menuButton.Int()];
        const bool hand = UsesHandMenu();
        handButtons.menu = input.now.*menuButton;
        handButtons.menuGrip = Options::rightHanded.On() ? input.now.rightGrip : input.now.leftGrip;
        GameInputState::a_button = !hand && handButtons.menu;
        input.now.*menuButton = false;
        GameInputState::left_trigger = input.rawLeftTrigger;
        GameInputState::right_trigger = input.rawRightTrigger;
        GameInputState::right_grip = input.rawRightGrip;
        GameInputState::right_stick_y = input.rightY;
    }

    void ShareMenuState() {
        MenuState::panelAllowed = !UsesHandMenu();
        MenuState::pokeInput = Options::panelDesign.Int() == 1 && !UsesHandMenu();
        MenuState::scale = Options::menuSize.Float();
        MenuState::rightHanded = Options::rightHanded.On();
        MenuState::holdToOpen = !Options::toggleMenu.On();
        bool wanted = !Runtime::Toasts().empty();
        MenuState::boardOpen = UsesHandMenu() && HandMenu::IsOpen();
        if (!wanted && Options::arrayList.On() && !MenuState::boardOpen.load()) {
            for (const auto& mod : Registry::Mods()) wanted = wanted || mod->enabled.load();
        }
        MenuState::hudWanted = wanted;
    }

    void TickHandMenu() {
        if (!UsesHandMenu()) {
            HandMenu::Close();
            return;
        }
        std::string reason = "unknown error";
        try {
            HandMenu::Tick(handButtons);
            return;
        } catch (const std::exception& error) {
            reason = error.what();
        } catch (...) {
        }
        HandMenu::Close();
        Options::menuStyle.Set(1.0f);
        Runtime::Notify("Touch board failed, using the laser panel", reason);
    }

    void ReportCost(double start, double inputEnd, double menuStart, bool newFrame) {
        static double total = 0.0;
        static double input = 0.0;
        static double menu = 0.0;
        static double since = start;
        static int frames = 0;
        static int steps = 0;
        const double end = Runtime::Now();
        total += end - start;
        input += inputEnd - start;
        menu += end - menuStart;
        frames += newFrame;
        ++steps;
        if (end - since < 5.0 || frames == 0) return;
        __android_log_print(ANDROID_LOG_INFO, "Blooded.AC", "mod cost: %.2f ms a frame, input %.2f ms, menu %.2f ms, %.1f steps a frame",
                            total * 1000.0 / frames, input * 1000.0 / frames, menu * 1000.0 / frames, static_cast<double>(steps) / frames);
        total = 0.0;
        input = 0.0;
        menu = 0.0;
        since = end;
        frames = 0;
        steps = 0;
    }

    void NewUpdate(Game::Player* instance, void* method) {
        oldUpdate(instance, method);
        static int lastFrame = -1;
        const int frame = ::Time::GetFrameCount();
        const bool newFrame = frame != lastFrame;
        lastFrame = frame;
        const double start = Runtime::Now();
        if (newFrame) {
            ShareInput();
            ShareMenuState();
        } else {
            Game::input.before = Game::input.now;
        }
        const double inputEnd = Runtime::Now();
        if (!Playable(instance)) return;
        Game::player = instance;
        Game::NetPlayer* localPlayer = Game::NetPlayer::Local();
        Online::Tick(localPlayer ? Room::Code() : "", localPlayer ? static_cast<std::uint32_t>(localPlayer->PlayerID()) : 0,
                     localPlayer ? localPlayer->DisplayName() : "");
        if (!configLoaded) {
            configLoaded = true;
            Runtime::CheckSupport();
            Config::Load(0);
            Plugins::Started();
            Runtime::Notify("Blooded.AC", "Loaded, open with " + Options::menuButton.Text());
            Runtime::Notify("Credits", "Menu by BloodedVR, mods by Rain.lol");
        }
        Guard::Tick();
        if (Online::Banned()) {
            if (!banCleared) {
                Runtime::DisableAll();
                Runtime::Tick();
                banCleared = true;
            }
            if (previousMenuStyle < 0) previousMenuStyle = Options::menuStyle.Int();
            if (Options::menuStyle.Int() != 0) Options::menuStyle.Set(0.0f);
            MenuState::panelAllowed = false;
            MenuState::boardOpen = true;
            MenuState::hudWanted = false;
            if (newFrame) TickHandMenu();
            ReportCost(start, inputEnd, Runtime::Now(), newFrame);
            return;
        }
        banCleared = false;
        if (previousMenuStyle >= 0) {
            Options::menuStyle.Set(static_cast<float>(previousMenuStyle));
            previousMenuStyle = -1;
        }
        {
            // The Console design only exists on the laser panel, so picking it there switches the menu style.
            static int lastDesign = -1;
            const int design = Options::panelDesign.Int();
            if (lastDesign >= 0 && design != lastDesign && design == 1 && Options::menuStyle.Int() == 0) {
                Options::menuStyle.Set(1.0f);
                Runtime::Notify("Console design", "Using the laser panel");
            }
            lastDesign = design;
        }
        Travel::Tick();
        Emotes::Tick(handButtons.menu, newFrame);
        if (newFrame) QuickWheel::Tick();
        CarMode::Tick(newFrame);
        if (newFrame) CarCrowd::Tick();
        Runtime::Tick();
        Plugins::EndFrame();
        HollowPurple::Tick();
        RedBlue::Tick();
        ItemMods::Tick();
        ItemLock::Tick();
        Prefabs::Tick();
        Giveaway::Tick();
        SpawnGuard::Tick();
        Domain::Tick();
        Jutsus::Tick();
        Swarm::Tick();
        WaterPump::Tick();
        Prop::Tick();
        EndlessGuns::Tick();
        Wings::Tick();
        Music::Tick();
        Room::Tick();
        Inventions::Tick();
        Builder::Tick();
        BlackHole::Tick();
        AirStrike::Tick();
        Missiles::Tick();
        RoomHost::Tick();
        WorldExploits::Tick();
        RockPrinter::Tick();
        BurgerBot::Tick();
        Loot::Tick();
        Kits::Tick();
        Experimental::Tick();
        MenuUsers::Tick();
        Concert::Tick();
        Royale::Tick();
        Game::TickEffects();
        Labels::Tick();
        const double menuStart = Runtime::Now();
        if (newFrame) {
            TickHandMenu();
            Mods::UpdatePlayers();
            NameList::Tick();
            Dumper::Tick();
            Tutorial::Tick();
        }
        ReportCost(start, inputEnd, menuStart, newFrame);
    }

    void OnLoaded() {
        const BNM::Class locomotion = Game::Find("GorillaLocomotion");
        if (!locomotion.IsValid()) return;
        auto update = locomotion.GetMethod("FixedUpdate", 0);
        if (!update.IsValid()) update = locomotion.GetMethod("Update", 0);
        if (!update.IsValid()) return;
        BNM::InvokeHook(update, NewUpdate, oldUpdate);
        Weapons::InstallHooks();
        Arms::InstallHooks();
        MonsterGrab::InstallHooks();
        RoomHost::InstallHooks();
        ItemMods::InstallHooks();
        Holding::InstallHooks();
        Protection::InstallHooks();
        Sound::InstallHooks();
        Speech::InstallHooks();
        Emotes::InstallHooks();
        Concert::InstallHooks();
    }
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    Net::UseJava(vm);
    BloodedVR::ModelExport::UseJava(vm, env);
    Mods::Register();
    Plugins::Load();
    XrHook::EnsureInstalled();
    BNM::Loading::AddOnLoadedEvent(OnLoaded);
    BNM::Loading::TryLoadByJNI(env);
    return JNI_VERSION_1_6;
}
