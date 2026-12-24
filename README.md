This project was written with the assistance of Anthropic's Claude Opus 5.6 Model.

# Super64 OS

A firmware built specifically for cheap ED64 and Super64 carts, made to feel a bit more elegant.

It has two parts:

- **The menu** runs on the N64. It plays N64, NES, SNES, Game Boy and Game Boy Color games, manages saves, has cheats for every system, and looks like something Nintendo might have shipped.
- **Super64 Manager** runs on Windows. It fills the SD card, downloads box art, cartridge pictures and cheats, and imports or exports saves.

| | |
|---|---|
| ![Start menu](docs/images/start-menu.png) | ![Game list](docs/images/game-list.png) |

> **Status:** version 1.0.1, tested in an emulated cart only. It has not been confirmed on a real Super 64 or ED64 Plus yet, so back up your SD card first.
> The menu is just a file on the card. Nothing is written to the cart itself, and putting the old file back undoes everything.

## Contents

- [Quick start](#quick-start)
- [Saving: read this once](#saving-read-this-once)
- **The menu:** [Controls](#controls) · [Start menu](#start-menu) · [Games](#games) · [Game pages](#game-pages) · [Cheats](#cheats) · [Emulators](#emulators) · [Saves](#saves) · [Homebrew](#homebrew) · [Settings](#settings) · [Files, music and patches](#files-music-and-patches) · [Crash screen](#crash-screen)
- **Super64 Manager:** [Overview](#super64-manager) · [Add games](#add-games) · [Art](#box-art-and-3d-cartridges) · [Cheats](#get-cheats) · [Saves](#import-and-export-saves) · [Install menu](#install-or-update-the-menu)
- [Troubleshooting](#troubleshooting) · [What is on the card](#what-is-on-the-card) · [Building](#building) · [Credits and licences](#credits-and-licences)

---

## Quick start

You need a Super 64 or ED64 Plus cart, an SD card formatted as **FAT32**, and a Windows 10 or 11 PC.

1. **Back up the SD card.** Copy everything on it to a folder on your PC.
2. **Open Super64 Manager** and check that the right drive is chosen at the top. There is nothing to install. Windows may warn about an unknown publisher, because the program is not signed. The `.exe` is not stored in this repository; [build it](#building) or use a copy you already have.
3. **Press Install menu.** This copies the menu and its emulators. A different menu that is already there is kept as `ED64P/OS64P-old.v64`.
4. **Press Add games** and pick your files, or drag files, folders and zips into the window.
5. **Put the card in the cart** and turn the console on.

<details>
<summary><b>Installing by hand, without the manager</b></summary>

1. On the card, rename `ED64P/OS64P.v64` to `OS64P-old.v64`.
2. Unzip `manager/firmware.zip` from this repository onto the top of the card. It holds an `ED64P` and a `menu` folder.
3. Copy your games anywhere on the card.

Without the manager, games show without art.
</details>

**Going back:** delete `ED64P/OS64P.v64` and rename `OS64P-old.v64` to `OS64P.v64`.

---

## Saving: read this once

These carts have **no battery**. Your save sits in the cart's memory until the menu copies it to the SD card, and that only happens after a RESET. If you just switch the console off, the save is lost.

| System | How to keep your save |
|---|---|
| **N64** | Save in the game → press **RESET** |
| **SNES** | Save in the game → press **RESET** |
| **NES** | Save in the game → press **L and R together** → choose **Save** → press **RESET** |
| **Game Boy / Color** | Save in the game → press **C-down** → press **RESET** |

Then **wait for the start menu to show "Saved"** before turning the power off.

If you forget, the start menu says "Not saved" the next time you turn the console on. Your last good save is still on the card.

---

# The menu

## Controls

| Button | What it does |
|---|---|
| D-pad or stick | Move. Left and right change tab |
| C-up / C-down | Jump 10 lines |
| A | Choose |
| B | Back |
| START | On the start menu: continue your last game. In the game lists and Files: open a menu with Saves, Menu settings and Device information |
| R | Options for the chosen item, where there are any |
| L | On a game's page: [cheats](#cheats) |
| Z | Extra details, on screens that mention it |

## Start menu

Opens after the startup animation. Press any button to skip the animation.

| Tile | Opens |
|---|---|
| 🟥 **Games** | Your game lists |
| 🟨 **Saves** | Game saves and Controller Paks |
| 🟦 **Settings** | Menu settings |
| 🟩 **Homebrew** | Homebrew N64 programs |

- **START** continues the last game you played.
- The top right corner shows the result of saving after a RESET.

## Games

**Rundown:** put games anywhere on the card, and they sort themselves into tabs.

| Tab | Shows |
|---|---|
| N64 | `.z64`, `.n64`, `.v64`, and `.rom` or `.bin` files that are N64 games |
| NES | `.nes` |
| SNES | `.sfc`, `.smc` |
| GB / GBC | `.gb`, `.gbc` |
| Recent | The last 8 games you played |
| Favorites | Up to 8 N64 games you picked. Press R here to remove one |
| Files | Every folder on the card, including zips and other file types |

How it works:

- The first visit after turning on looks through the card. Results are remembered: after the first time only new or changed games are opened, so later scans are much quicker. If you switch off during a long first scan, it carries on from about where it was.
- Files are checked, not just their names. A broken `.nes` or `.gb` file is left out, and so is any copy of this menu.
- ROM hacks normally show under **N64**, because they keep the original game's ID.
- The lists hold up to 6,000 games, or 4,000 without an Expansion Pak. The rest are still under Files.
- Games inside zips only show under **Files**. Extract them there, or let the manager unpack them.

If the game has art, its box and a **spinning 3D cartridge** appear beside the list.

## Game pages

Press **A** on a game to open its page, and **A** again to play.

| | |
|---|---|
| ![Game page](docs/images/game-page.png) | ![Loading](docs/images/loading.png) |

N64 pages show the save type, region, and whether the game uses an Expansion Pak, Rumble Pak or Transfer Pak. More is available from these buttons:

- **L:** [cheats](#cheats), on every system's games
- **Z:** details
- **START:** advanced information
- **R:** options for this game

| R option | Use it when |
|---|---|
| Set CIC Type | A hack or unusual ROM does not start |
| Set Save Type | A hack does not save. Leave it on Automatic otherwise |
| Set TV Type | You want to force PAL, NTSC or MPAL |
| Write Cheat Codes | You have GameShark codes of your own. See [cheats](#your-own-codes) |
| Clear RDRAM on boot | A game needs clean memory to start |
| Add to favorites | You want it in the Favorites tab |

These choices are kept in a small `.ini` file next to the game.

## Cheats

**Rundown:** every N64, NES, SNES and Game Boy game has a Cheats page. Get the cheats with the manager, press **L** on the game, switch on what you want, and start.

![Cheats](docs/images/cheats.png)

1. On a PC, open the card in Super64 Manager and press **Get cheats**. See [Get cheats](#get-cheats).
2. In the menu, open a game with **A**, then press **L**.
3. Move to a cheat and press **A** to switch it on or off.
4. Press **START** to start with cheats, or **Z** to start without them.

| Button | On the Cheats page |
|---|---|
| A | Switch the cheat on or off |
| START | Start with cheats |
| Z | Start without cheats |
| R | Switch everything off |
| Left / right | Move a page. With the C buttons, 100 lines |
| B or L | Back to the game's page |

- **Playing normally never uses cheats.** Pressing A on the game's page starts it clean, whatever is switched on.
- **Your choices are remembered** on the card, and the ones that are on move to the top of the list.
- **Start with one or two.** Codes can clash, and some crash a game. If that happens, press RESET and switch some off.
- **Cheats can end up in your save.** Back the save up first if it matters: [Saves](#saves).

### N64 cheats

- They need an **Expansion Pak**. NES, SNES and Game Boy cheats do not.
- A few games use the Expansion Pak themselves, such as Donkey Kong 64 and Majora's Mask. Cheats share its memory there, so they are more likely to crash.
- Codes marked "Must Be On" are added for you when any other cheat is on.
- Codes that need the GameShark's own button cannot work and are left out of the list.
- Homebrew has no cheats.

### Your own codes

- **Any system:** put a RetroArch cheat file next to the game, with the same name but ending in `.cht`. The manager can do this too: right-click the game and choose **Import cheat file**.
- **N64:** press **R** on the game's page and choose **Write Cheat Codes**. They are kept in a `.datel` file and appear on the Cheats page after the others.

| System | Codes it understands |
|---|---|
| N64 | GameShark and Action Replay: `8033B21D 0064` |
| NES | Game Genie `SXIOPO`, and plain `075A:09` |
| SNES | Game Genie `C2DC-8405`, and Pro Action Replay `7E0DBE63` |
| Game Boy / Color | Game Genie `3EF-9FB-191`, and GameShark `010238CD` |

## Emulators

**Rundown:** choose an NES, SNES or Game Boy game like any other. The right emulator starts by itself.

| | NES | SNES | Game Boy / Color |
|---|---|---|---|
| Emulator | Neon64 v2 | sodium64 | gb64 |
| A, B | A, B | See below | A, B |
| Start | START | A | START |
| Select | Z | B | Z |
| Emulator's own menu | L + R | START | C-left |
| Keep your save | L + R → Save | Automatic | C-down |

- **SNES:** the A, B, X and Y buttons are on the C buttons.
- **Game Boy extras:** hold **C-up** to go back to the moment you last pressed C-down. **C-right** fast forwards.
- Every game's page repeats its controls.
- RESET is still needed after all of these. See [Saving](#saving-read-this-once).

Not every game works. SNES games are the hardest for the N64, so expect some to run slowly or not at all. Game Boy Advance games are not supported.

## Saves

**Rundown:** look after every save without a PC. Left and right move between the tabs.

| | |
|---|---|
| ![Saves](docs/images/saves.png) | ![Controller Pak](docs/images/controller-pak.png) |

### Game saves

Lists every save on the card. Press **A** on one:

| Choice | What it does |
|---|---|
| Back up | Makes a copy that playing does not touch |
| Restore backup | Goes back to that copy |
| Restore earlier save | Goes back to the save before the last change. Doing it again undoes it |
| Delete | Removes the save. "Restore earlier save" brings it back. Deleting a second time removes it for good |

Every time you play and save, the one before is kept as the earlier save.

### Pak 1 to Pak 4

These are the Controller Paks plugged into each controller.

- **A:** back up one note (one game's data) to the card
- **Z:** back up the whole pak
- **R:** format the pak, delete a note, or repair the pak's serial number

### Pak backups

Everything you backed up, plus paks imported on the PC. Press **A** on one to copy it to a real Controller Pak or delete it.

- Copying a **whole pak** replaces everything on the real one.
- Copying a **note** keeps the other notes.

Backups are numbered instead of dated, because these carts have no clock.

## Homebrew

N64 programs that are not retail games go here, not in the N64 tab. The menu tells them apart by the game ID inside the file. Homebrew for the NES, SNES or Game Boy stays in those systems' tabs.

## Settings

| Setting | What it does |
|---|---|
| **General** | |
| Dark Mode | A night sky with stars, a moon and a late sunset, with white text. See [dark mode](#dark-mode) |
| Widescreen Menu (16:9) | Draws the menu narrower, so it looks right on a TV that stretches the picture to 16:9. **Games are not changed** |
| Default Directory | Where Files opens. Set it from Files: press R, then "Set current directory as default" |
| Use Saves Folder | Keeps saves in a `saves` folder next to the games. Leave this on, because the manager expects it |
| Wrap File List | Going past the end of a list in Files jumps back to the top |
| Show Full ROM Descriptions | Shows long descriptions, for games that have description files |
| Shadow Controller Pak | Experimental. Gives each game its own pak on the card, using the real pak in controller 1. Back up that pak first |
| **Browser** | |
| Show Hidden Files, Saves Folder, Save Files, Cheat Files | What appears under Files |
| **Audio** | |
| Sound Effects, Background Music, Track | Sound in the menu. Four tracks are included. Music is off to begin with |
| **System** | |
| PAL60 Mode | 60 Hz picture on PAL consoles. Some TVs may show a dark picture |
| Fast Reboot ROM | **Leave this off.** These carts cannot do it, and N64 games will not start while it is on |

Press **R** in Settings to reset everything or remove a background picture.

If a setting makes the picture unusable, edit `menu/config.ini` on a PC. That file also has `force_progressive_scan`, for TVs that struggle with an interlaced picture.

### Dark mode

![Start menu in dark mode](docs/images/dark-start.png) ![A game's page in dark mode](docs/images/dark-game.png)

Open **Settings** from the start menu, choose **Dark Mode** and press **A**. It changes straight away and is remembered. A background picture of your own stays, but is darkened so the white text is readable. The crash screen always keeps the normal look.

## Files, music and patches

**Rundown:** the Files tab opens more than games. These features come from N64FlashcartMenu, which this project is based on, and **have not been tested on these carts**.

| File | What A does |
|---|---|
| Folder or `.zip` | Opens it. Files inside a zip can be extracted |
| `.png`, `.jpg` | Shows the picture. Press A again to make it the menu's background (640×480 at most) |
| `.mp3` | Plays it. Left and right seek, up and down change track, R changes the play mode |
| `.txt`, `.ini` | Shows the text |
| `.ips`, `.bps`, `.ups`, `.aps`, `.xdelta` | Applies a ROM patch: pick the patch, then the original game. The original file is not changed |
| `.cht` | Shows the text. Turn on Cheat Files in Settings to see these |
| `.datel` | Opens the N64 code editor |

Press **R** on a file for its properties, to delete it, or to set the start folder.

64DD disks are listed under Files but cannot run on these carts.

The original menu's own guides are in [`firmware/docs`](firmware/docs). They are more detailed, but some screens and buttons differ here.

## Crash screen

![Crash screen](docs/images/crash-screen.png)

If the menu crashes, it says what went wrong and what led up to it.

- **A** switches to the technical details and back.
- **RESET** starts again.

A photo of this screen is the best thing to include when reporting a problem.

---

# Super64 Manager

**Rundown:** choose the card, and manage everything on it from three tabs.

![Super64 Manager](docs/images/manager-games.png)

| Tab | For |
|---|---|
| **On the card** | Games on the SD card: add, remove, get art and cheats, install the menu |
| **Saves** | Import, export, back up and restore saves |
| **On this PC** | Your own game folder, compared with the card |

**Choosing the card:** the list at the top shows removable drives. Press **Refresh** after putting a card in. "Choose another folder" also works with a folder on your PC, which is handy for trying things out.

## Add games

**From files:** press **Add games**, or drag files, folders or zips into the window.

**From a folder:**

1. Open **On this PC** and press **Choose folder**.
2. Everything not on the card yet is ticked for you.
3. Press **Copy ticked games to card**.

What happens to each game:

- It goes into a folder for its system: `N64`, `NES`, `SNES`, `GB`, `GBC` or `Homebrew`.
- `.v64` and `.n64` files are converted to `.z64`, and SNES copier headers are removed. Your originals are not changed.
- Games in zips are unpacked. **7z and RAR are not supported**, so extract those first.
- A game that is already there is skipped.

Three boxes at the bottom right control this:

- **Use official game names** renames known games to their standard name.
- **Download art** gets pictures while adding.
- **Download cheats** gets cheat lists while adding.

**Remove** deletes the chosen games with their art and cheats, but keeps their saves.

## Box art and 3D cartridges

- **Get art** with nothing chosen fills in every game that is missing a picture.
- **Get art** with games chosen gets art for just those. If they already have both pictures, it downloads them again.
- **Right-click a game** to choose your own box or cartridge picture. Good for homebrew and hacks.

The cartridge photo becomes the 3D model on the N64. The menu traces its outline and gives it thickness, so a photo with a see-through or plain white background works best.

## Get cheats

**Rundown:** cheats come from RetroArch's online database, for N64, NES, SNES, Game Boy and Game Boy Color. The Cheats column shows how many each game has.

- **Get cheats** with nothing chosen fills in every game that has none.
- **Get cheats** with games chosen looks for new ones for just those. What you switched on stays on, and cheats you added yourself are kept.
- **Right-click a game** for **Import cheat file** (a `.cht` from this PC) and **Delete cheats**.

Codes only work on the exact version of a game they were made for. The manager checks the region, and for N64 also the revision, and leaves a game empty rather than give it codes for another version. Codes the menu cannot use are left out.

**Use official game names** helps here: a renamed game or a hack may not be recognised.

## Import and export saves

**Rundown:** downloaded saves are converted for your cart. Each emulator stores saves its own way, so copying the files by hand usually does not work.

| | |
|---|---|
| ![Saves tab](docs/images/manager-saves.png) | ![Import window](docs/images/manager-import.png) |

### Importing

1. Add the game to the card first.
2. Open **Saves** and press **Import saves**, or drag the files in. Zips work.
3. Check the suggested game, and change it if it is wrong.
4. For some N64 saves, say whether it came from a **PC emulator** or a **real cartridge or flashcart**. The program works this out when it can, and tells you when it is guessing.
5. Press **Import**. The save that was there is kept as the earlier save.

| Type | Works with |
|---|---|
| N64 | `.eep`, `.sra`, `.fla`, `.sav`, and RetroArch's `.srm` |
| NES, SNES, Game Boy | `.sav`, `.srm` |
| Controller Pak | `.mpk`, `.pak`, DexDrive `.n64`, and paks inside RetroArch's `.srm` |

Controller Paks go to **Pak backups**. Copy them to a real pak from the N64's [Saves](#saves) screen.

**Does not work:** save states, GameShark saves, SNES saves over 32 KB, and Game Boy tilt-sensor carts such as Kirby Tilt 'n' Tumble. Clock settings in Game Boy saves are not carried over.

### Exporting

Choose a save and press **Export**. For N64 games, pick where it is going: Project64 and similar, RetroArch, or a flashcart. Other systems export a normal `.sav` or `.srm`.

### Everything else on this tab

| Button | What it does |
|---|---|
| Back up | Makes a copy on the card |
| Restore backup | Goes back to that copy |
| Restore earlier | Goes back to the save before the last change. Doing it again undoes it |
| Delete | Same rules as on the N64: the first delete can be undone |
| Save all to zip | Copies the saves of every game to one file on your PC. Pak backups are not included; use Export for those |

**If a game does not see its imported save,** right-click the save and choose **Fix byte order**. Doing it again undoes it.

## Install or update the menu

Press **Install menu**. Games, saves and settings are not touched. The status bar shows which version is on the card, and says when an update is available.

---

# Troubleshooting

| Problem | Try this |
|---|---|
| "Can't read the SD card" | Format the card as **FAT32** on a PC. Cards over 32 GB usually come as exFAT |
| Menu does not start | Put your old `OS64P.v64` back. Then start this menu like a game from there, to see whether it runs at all: copy `ED64P/OS64P.v64` from `firmware.zip` to the card and rename it to end in `.z64`. Saving does not work when it is started this way |
| "Not saved" on the start menu | The power went off before a RESET. See [Saving](#saving-read-this-once) |
| NES or Game Boy save is missing | Those need an extra step before RESET. See [Saving](#saving-read-this-once) |
| "The emulator is missing" | Press **Install menu** in the manager |
| A game is in the wrong tab | Hacks show under N64, and homebrew under Homebrew. This is normal |
| A game is missing from its tab | The file may be damaged or zipped. Look for it under Files |
| No art for a game | Use official game names, or right-click the game in the manager and choose a picture |
| Imported save does not show up in the game | Check that it is from the **same region** as your game, then try **Fix byte order** |
| A game crashes or misbehaves with cheats | Switch some off, and try one at a time. The codes may be for another revision |
| "N64 cheats need an Expansion Pak" | There is none in the console, or it is loose |
| No cheats for a game | Nothing is known online for that version, or the file has an unusual name. Add it again with **Use official game names** |
| No N64 game starts | Make sure **Fast Reboot ROM** is off in Settings |

---

# What is on the card

```
ED64P/OS64P.v64          the menu
menu/config.ini          settings
menu/library.txt         remembered scan results (safe to delete)
menu/emulators/          the NES, SNES and Game Boy emulators
menu/art/                box and cartridge pictures
N64/, NES/, SNES/ ...    games (any folders work)
  NAME.cht               a game's cheats, and which are on
  saves/NAME.sav         a game's save
  saves/NAME.sav.bak     the one before it
  saves/NAME.sav.backup  a backup you made
cpak_saves/              Controller Pak backups
```

---

# Building

### The menu

1. Install the [libdragon](https://github.com/DragonMinded/libdragon) GCC toolchain and set `N64_INST`.
2. Clone the SDK named in `firmware/.gitmodules` at commit `db6698d2dcf744353053bdfde152761b6e0e3275`, and run its `build.sh --no-examples`.
3. In `firmware/`, run `make ed64-clone`. The result is `output/OS64P.v64`.

### The emulators

They only need building if you change them. Each starts from the project and commit named under [Credits](#credits-and-licences):

| Emulator | How the cheat support is added |
|---|---|
| sodium64 | Apply `firmware/tools/s64/sodium64-cheats.patch`, then run `make` |
| Neon64 | Apply `firmware/tools/s64/neon64v2-cheats.patch`, then run `make` |
| gb64 | Run `firmware/tools/s64/gb64/patch.py romwrapper/gb.n64 gb64.z64` on the ready-made program in its repository |

### The manager

Run `manager/build.sh`. It needs Mono's `mcs`; on Windows, `csc` takes the same arguments. It packs these files into the program:

| File | Comes from |
|---|---|
| `firmware.zip` | The built menu and the emulators. **Replace the menu inside it after changing the firmware** |
| `carts.gz` | `make_carts.py` and LaunchBox's `Metadata.zip` |
| `cheats.gz` | `make_cheats.py` and a clone of the libretro database. Only the file names; the cheats are downloaded |
| `savetypes.txt` | `make_savetypes.py` and the menu's `rom_info.c` |

### Where things are

| Part | File |
|---|---|
| Cart and save driver | `firmware/src/flashcart/ed64/ed64_vseries*.c` |
| Start menu, Saves screen | `firmware/src/menu/views/premenu.c`, `saves.c` |
| Game scanning and sorting | `firmware/src/menu/library.c`, `disk_cache.c` |
| 3D cartridges | `firmware/src/menu/ui_components/cart3d.c` |
| Look and startup animation | `firmware/src/menu/ui_components/ipl.c` |
| Cheats | `firmware/src/menu/cheat_codes.c`, `cheat_list.c`, `views/cheats.c` |
| N64 cheat engine | `firmware/src/boot/cheats.c` |
| Dark mode sky | `firmware/src/menu/ui_components/sky.c`. The colours are in `constants.h` and `fonts.c` |
| Crash screen | `firmware/src/menu/crash.c` |
| Manager: window | `manager/Ui.cs` |
| Manager: games and art | `manager/Core.cs` |
| Manager: cheats | `manager/Cheats.cs` |
| Manager: save conversion | `manager/Saves.cs` |

---

# Credits and licences

- The menu is a fork of [N64FlashcartMenu](https://github.com/Polprzewodnikowy/N64FlashcartMenu) by Mateusz Faderewski, Robin Jones and contributors. The menu and the manager are **AGPL-3.0**: anyone you give the menu to must be able to get its source code too.
- Emulators inside `manager/firmware.zip`, changed only to add cheats: [Neon64 v2](https://github.com/hcs64/neon64v2) by hcs (commit a0d110f), [sodium64](https://github.com/Hydr8gon/sodium64) by Hydr8gon (GPL-3.0, commit a4c75d3) and [gb64](https://github.com/lambertjamesd/gb64) by lambertjamesd (MIT, commit a5ce8da).
- Art comes from the [libretro thumbnails](https://github.com/libretro-thumbnails), the [LaunchBox Games Database](https://gamesdb.launchbox-app.com) and RetroGameCorps' [N64 label pack](https://github.com/retrogamecorps/Analogue-3D-Images). Game names and cheats come from the [libretro database](https://github.com/libretro/libretro-database).
- Lettering is based on M PLUS Rounded 1c.

Full licence texts are in [`licenses/`](licenses) and [`LICENSE.md`](LICENSE.md).

No games are included. Not affiliated with Nintendo. Game names and box art in the screenshots belong to their owners.
