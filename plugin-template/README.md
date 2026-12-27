# Blooded.AC plugin template

Make your own mods for the [Blooded.AC](https://github.com/turuturutur843-rgb/Blooded.AC) menu. A plugin is one `.so` file. It gets its own page in the menu's **Plugins** tab, with your mods and your settings on it.

## Make a plugin

1. Open `src/plugin.cpp`. Change the name, version and author in `BLOODEDVR_PLUGIN(...)`.
2. Change the mods inside, or copy one of the files from `examples` over it.
3. Build it. There are two ways:

**On GitHub, without installing anything**

1. Make a new repository on GitHub and upload everything in this folder, including the `.github` folder.
2. Open the **Actions** tab and wait for the green tick.
3. Open the finished run and download **plugin** at the bottom. The zip has your `.so` in it.

**On your PC**

You need CMake, Ninja and the Android NDK (27 or newer).

```powershell
.\build.ps1 -Ndk 'C:\path\to\ndk'
```

The result is in the `out` folder. Add `-Examples` to build the examples too.

To change the file name, edit `PLUGIN_FILE` in `CMakeLists.txt`.

## Put it in the menu

1. Connect your headset and copy the `.so` to `Android/data/woosterGames.animalCompany/files/Blooded.AC/Plugins`. The menu makes that folder the first time it runs.
2. Start the game, open the **Plugins** tab and press **Use (your plugin)**. Press it again to say that you trust it.
3. Restart the game. Your plugin now has its own page in the **Plugins** tab.

After you replace the file with a new version, turn it on again in the same way. If a plugin closes the game, the menu turns it off the next time and shows which mod did it.

**Only use plugins from people you trust.** A plugin is a real program and can do anything the game can.

## A small example

```cpp
#include <bloodedvr_plugin.hpp>

BLOODEDVR_PLUGIN("My First Plugin", "1.0", "Your Name") {
    bloodedvr::Number power("Jump Power", 6, 1, 20, 1);

    bloodedvr::Toggle("Super Jump", "Press A to jump, also in the air").OnTick([=] {
        if (!bloodedvr::Pressed(bloodedvr::A)) return;
        bloodedvr::Vec3 velocity = bloodedvr::Velocity();
        velocity.y = power;
        bloodedvr::SetVelocity(velocity);
    });
}
```

The code between the braces runs once, when the game starts. Only add mods and settings there. Everything that uses the player or the game goes inside the mods.

## What you can add

| Code | What it makes |
| --- | --- |
| `bloodedvr::Toggle(name, about)` | A mod you switch on and off. Add `.OnTick(...)` for code that runs all the time while it is on, `.OnEnable(...)` and `.OnDisable(...)` for code that runs once |
| `bloodedvr::AddButton(name, about, code)` | A button that runs your code once |
| `bloodedvr::Number(label, value, low, high, step)` | A number setting. Use it like a `float`. With whole numbers only, it steps in whole numbers |
| `bloodedvr::Switch(label, on)` | An on/off setting. Use it like a `bool` |
| `bloodedvr::Choice(label, {"One", "Two"})` | A setting with a list. `.Picked()` is 0 for the first one |

Settings are saved for you. To use one inside a mod, write `[=]` at the start of the mod's code, as in the example.

## What you can use inside a mod

| Code | What it does |
| --- | --- |
| `Pressed(button)`, `Held(button)` | Buttons: `A`, `B`, `X`, `Y`, `LeftGrip`, `RightGrip`, `LeftTrigger`, `RightTrigger`, `LeftStick`, `RightStick`. The button that opens the menu is never sent to plugins |
| `Input()` | Also has the sticks: `leftX`, `leftY`, `rightX`, `rightY` |
| `Head()`, `LeftHand()`, `RightHand()` | Where they are: `.position` and `.rotation` |
| `Forward(pose)`, `Up(pose)`, `Right(pose)` | The directions of a hand or the head |
| `Velocity()`, `SetVelocity(v)`, `AddVelocity(v)` | Your speed |
| `Teleport(position)` | Moves you |
| `Raycast(from, direction, distance)` | What is in that direction, or nothing. Has `.point`, `.normal` and `.distance` |
| `SpawnItem(id, position, velocity)` | Spawns an item, for example `item_banana`. The menu's spawn limits count here too. Gives `false` if it could not |
| `Players()` | The other players: `.name`, `.position` and `.distance`. The list is renewed once a second |
| `Label(text, position, size, color)` | Text in the world. Call it on every tick to keep it |
| `Beam(from, to, width, color)` | A line in the world. Call it on every tick to keep it. At most 64 at once |
| `Vibrate(left, strength, seconds)` | Vibrates a controller |
| `Notify(text)` | Shows a message |
| `Log(text)` | Writes to the headset's log, under `Blooded.AC` |
| `Folder()` | A folder for your own files. Create it before you use it |
| `Now()`, `Delta()` | The time in seconds, and the time since the last tick |
| `GameSymbol<Function>(name)` | For experts: a function of the game's `libil2cpp.so` by name |

Write `bloodedvr::` in front of all of them.

## Good to know

- Names can have up to 24 letters. Use plain English letters and numbers.
- If a mod throws a C++ exception, the menu turns that mod off and shows the message.
- Do not wait or sleep inside a mod, because the whole game waits with it. Use `Now()` to do something later, as `examples/item_fountain.cpp` does.
- A plugin made for one version of the plugin system keeps working in newer menus.

## License

This template is under the [Sillys-Source-Available-License](LICENSE). In short: use it, change it and share your plugins for free, give credit to SillyStudios, keep the license and do not sell them.
