# Super64 OS

A firmware built specifically for cheap ED64 and Super64 carts, made to feel a bit more elegant.
Includes a Windows program that fills the SD card.

![Screens](docs/screens.png)

- **`firmware/`** - the menu, a fork of [N64FlashcartMenu](https://github.com/Polprzewodnikowy/N64FlashcartMenu)
- **`manager/`** - Super64 Manager for Windows (C#): adds games, downloads art, imports and exports saves, installs the menu
- **`docs/USER-GUIDE.txt`** - installing, controls and how saving works

The menu is a file on the SD card (`ED64P/OS64P.v64`). Nothing is flashed to the cart.
Tested in an emulated cart only, not yet on real hardware.

## Building the menu

1. Install the libdragon GCC toolchain and set `N64_INST`.
2. Clone the SDK named in `firmware/.gitmodules` at commit `db6698d2dcf744353053bdfde152761b6e0e3275` and run its `build.sh --no-examples`.
3. In `firmware/`, run `make ed64-clone`. The result is `output/OS64P.v64`.

## Building the manager

Run `manager/build.sh` (needs Mono's `mcs`). It embeds `firmware.zip`, which holds the built menu and the
emulators, so update that file after changing the menu. `savetypes.txt` comes from `make_savetypes.py` and the menu's
`rom_info.c`; rebuild it if that table changes. `carts.gz` comes from `make_carts.py` and LaunchBox's metadata.

## Where things are

| | |
|---|---|
| Cart and save driver | `firmware/src/flashcart/ed64/ed64_vseries*.c` |
| Start menu, saves | `firmware/src/menu/views/premenu.c`, `saves.c` |
| Game sorting | `firmware/src/menu/library.c` |
| 3D cartridges | `firmware/src/menu/ui_components/cart3d.c` |
| Crash screen | `firmware/src/menu/crash.c` |
| Save conversion | `manager/Saves.cs` |

## Licences

The menu and manager are AGPL-3.0. `manager/firmware.zip` also contains these unmodified emulators:
[Neon64 v2](https://github.com/hcs64/neon64v2) (commit a0d110f), [sodium64](https://github.com/Hydr8gon/sodium64)
(GPL-3.0, commit a4c75d3) and [gb64](https://github.com/lambertjamesd/gb64) (MIT, commit a5ce8da). See `licenses/`.
