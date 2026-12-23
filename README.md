![NoMoreForcedWalk](images/banner.png)

# NoMoreForcedWalk

**Run and sprint in every place that forces you to walk.** Hotels, shops, apartments, clubs, restricted areas: Jason and Lucia move at your pace, not the building's.

Made by **KRT BRT**. One small plugin for [VISE](https://github.com/letilav0/VISE), single-player only.

## What it does

- Walk, run and sprint indoors with the same controls as on the street.
- Works for Jason and Lucia, and follows you when you switch between them.
- Outside missions it also lifts the speed limits that the game's own scripts put on you.
- In missions, scenes that are written to be walked stay that way, so nothing gets out of step. There is a switch if you want to run there too.
- Changes no game files and never touches your save file. Delete the plugin and the game walks as before.
- **Stays installed when you update Vodka or VISE.**

## What you need

- A PC runner with **VISE 0.5.2 or newer**.
- Game build **1.0.2.1**.

Tested on Vodka 0.9.0-rc.4 with VISE 0.5.2. Other runners that load VISE plugins should work too, but I have not tried them. Reports are welcome.

## Install

**With Americas Launcher**

1. Close the game.
2. Open **Mods**, then **Browse Portwatch mods**, and search for `NoMoreForcedWalk`.
3. Pick your runner, choose **Review install**, then **Install**.

**By hand**

1. Close the game.
2. Download the zip from the [latest release](../../releases/latest).
3. Put `NoMoreForcedWalk.asi` from its `plugins` folder into the `plugins` folder next to your runner's `.exe`.

It is on as soon as the game loads.

Had version 1.0.0? That one was a script. Delete `NoMoreForcedWalk.luau` from the `scripts` folder; the plugin replaces it.

## Switches

Open the VISE menu (Insert or F4), go to **Extensions & Custom Menus**, then **NoMoreForcedWalk**:

| Switch | Default | What it does |
|---|---|---|
| Run and sprint everywhere | on | The mod itself |
| Also in scripted walking scenes in missions | off | Lifts the walking pace in mission scenes too |

Your choices are remembered, in `plugins\NoMoreForcedWalk.ini`.

## Updates

- **Vodka:** updating a ready-made Vodka replaces its `scripts` folder, and added scripts are lost with it. That is why this mod is a plugin: the `plugins` folder is kept.
- **VISE:** its installer leaves other people's plugins alone.
- **The game:** the mod finds the game's functions by name through VISE. If a new game version isn't supported yet, the mod does nothing and says so on its menu page.

## Good to know

- Places that hold you completely still, such as some scripted scenes, are left to the game.
- If you carry something that slows you down, it still does.

## Remove

Delete `NoMoreForcedWalk.asi` (and `NoMoreForcedWalk.ini`, if it is there) from the `plugins` folder.

## How it works

Indoor places put a tag on the player, and the tag picks a movement profile that stops at a walk. The game has a setting on each character, "can sprint in interior", that makes it use the street profile instead. The plugin keeps that setting on for whoever you are playing.

The whole source is in [`src`](src). To build it yourself, run `build.cmd` (needs Visual Studio 2022 or its Build Tools with the C++ tools).

## Credits and licence

Made by KRT BRT, [MIT licence](LICENSE). `vise.h` and `vise_menu_ext.h` are VISE's plugin interface by letilav0, also [MIT](src/LICENSE-VISE.txt).
