# Developer's Guide

This page contains details on setting up the development environment for writing your own software for the GameTiger console.

## Building the firmware

First install the required packages. On Debian or Ubuntu:
```bash
sudo apt-get update
sudo apt-get install git cmake build-essential gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
```

On a Mac, with [Homebrew](https://brew.sh):
```bash
brew install git cmake
brew install --cask gcc-arm-embedded
```

Clone the firmware repo with its `sdk` submodule ([GameTiger SDK](https://github.com/GameTiger-console/sdk), which has the board, drivers, and engine shared with the separate programs):
```bash
git clone --recurse-submodules https://github.com/GameTiger-console/firmware GameTiger
```

Clone version 2.3.1 of *pico-sdk*, the version the firmware is tested with. The GameTiger board definition is part of this repo, so the standard SDK works.

```bash
git clone -b 2.3.1 https://github.com/raspberrypi/pico-sdk
git -C pico-sdk submodule update --init lib/tinyusb
```

Set required environment variables (make sure to use proper paths depending upon your setup)

```bash
export PICO_SDK_PATH=$PWD/pico-sdk
```

Now let us compile the software for GameTiger console

```bash
cd GameTiger
cmake -S firmware -B build
cmake --build build -j4
```

The SDK also needs *picotool* 2.3.0 or later. If none is installed, it downloads and builds one. If CMake reports an incompatible version, update yours or add `-DPICOTOOL_FORCE_FETCH_FROM_GIT=1` to the first command.

When changing the SDK version, delete the *build* folder first.

Once the compilation is successful, `GameTiger.uf2` (lite: only home screen, *Settings*, and *About*, loading `.tiger` programs from the card) is generated in `build`. To also build `GameTiger-full.uf2` with the latest releases of the programs in `apps.json` bundled into flash, pass `-DGAMETIGER_APPS=ON` (or a path to a custom `apps.json`) to CMake:

```bash
cmake -S firmware -B build -DGAMETIGER_APPS=ON
cmake --build build -j4
```

Power on the console by holding the *boot* button and copy `GameTiger.uf2` or `GameTiger-full.uf2` to the device.

Prebuilt firmware is available on the [releases page](https://github.com/GameTiger-console/firmware/releases).

## Running the tests

They build the home screen, flash-bundled and SD card programs, settings, and USB storage for a computer, and find crashes, hangs, and access outside of arrays. They also run on GitHub for each change. The SDK and each program repository have their own `tests/run.sh`.

```bash
firmware/tests/run.sh
```

Given a folder, they also save screenshots and sounds there:

```bash
firmware/tests/run.sh screenshots
```

### Checking on an emulated chip

`tools/emulator` runs the real binaries on [rp2040js](https://github.com/wokwi/rp2040js), and finds problems that the tests cannot, such as code that is too slow. It needs Node.js and `arm-none-eabi-nm`. `npm ci` also downloads the boot ROM of the chip.

```bash
cd tools/emulator
npm ci
# The firmware, without sound
QUIET=1 npx tsx firmware.ts ../../build/GameTiger.uf2 ../../build/GameTiger.elf out "1:splash,1.1:+A,1.2:-A,1.6:home" 50
# Doom, with both cores, the flash cache and the speed of the display
D=../../../doom/build; TIGER=$D/doom.tiger npx tsx program.ts $D/out/src/doom_tiny.bin $D/out/src/doom_tiny.elf out "0.6:+S,0.7:-S,0.9:menu" 50
python3 sheet.py out/sheet.png out/*.ppm   # Pictures side by side
```

The script is a list of `seconds:action`. `+A` and `-A` press and release a key: U, D, L and R for the directions, A, B, S for Start and E for Select. Other words save a picture with this name. The last number is the time limit in seconds. For the firmware, `TIME=_ZN12PythonScreen4drawEP7Display` measures how long this function takes, and `NOTE=0x47545245` starts as if a separate program had just ended. The emulated chip cannot calculate checksums with its DMA, so the firmware shows separate programs as damaged there.

`program.ts` also takes `CARD=file`, an image of a card, and `CARD_OUT=file` stores the card with its changes.

`CARD=file` gives the firmware an image of a microSD card. Without it there is none, and the speeds are estimates. One second of Doom takes about 12 seconds.

### Running the firmware in QEMU

`tools/qemu` runs the firmware at its real speed, with the display, sound, keys, microSD card, Doom and the PC emulator. It needs the [emulator of the console](https://github.com/GameTiger-console/emulator), which is QEMU with patches, in the folder `emulator` next to this repository. To build it, with Ninja, pkg-config, GLib and Pixman installed (`brew install ninja pkgconf glib pixman`):

```bash
cd ..
git clone https://github.com/GameTiger-console/emulator
cd emulator
scripts/setup.sh && scripts/build.sh
```

The scripts need the packages in `tools/requirements.txt`.

```bash
python tools/qemu/card.py card.img game.gb ../gb-emu/build/gameboy.tiger               # Makes a card, or adds files to it
python tools/qemu/console.py --card card.img --flash flash.bin                          # The console in a window
python tools/qemu/console.py --card card.img --script "4:menu,4.2:A,6:list" --out out   # Pictures, without a window
python tools/qemu/test.py                                                               # Compares the screens with tools/qemu/pictures
```

In the window, the keys are the arrows, X for A, Z for B, Return for Start and Backspace for Select. The file for `--flash` keeps the settings, scores and saves.

`test.py` takes less than a minute. It fetches the latest releases listed in `apps.json` (use `--program file.tiger` to substitute a local build), skips any that are missing, and tests the menu, Python, Game Boy, NES, Media, Doom, PC Emulator, and a flash-bundled firmware (`bundle`). It checks the pictures, the frame rate, a sound, saved progress, and going back to the firmware and on with the last game. The pictures are not part of the repository: run `test.py --update` once with a firmware that works, and again after a change of the screens. Look at the new ones, as later runs compare with them. With `--out folder`, it saves what the display showed when a test failed.

QEMU does not copy how long the chip takes: slow code runs faster there than on the console. Use `tools/emulator` to measure time.

## Repository layout

| Folder | Contents |
|---|---|
| `firmware/src` | The home screen, settings, *About*, USB storage and `main.cpp` |
| `firmware/assets/generated` | Sprite headers, written by the scripts in `tools` |
| `firmware/tests` | Tests that run on a computer |
| `sdk` | Submodule from the [GameTiger SDK](https://github.com/GameTiger-console/sdk): board definition for the Pico SDK, drivers, the engine of screens, the format of separate programs and the tools to make them |
| `apps.json` | List of program repositories bundled into `GameTiger-full.uf2` by `tools/bundle.py` |
| `tools` | Bundler (`bundle.py`), scripts for sprites, icons and menu recording, the emulated chip, and the console in QEMU |
| `docs` | These guides, and the pictures of the README |
| `assets` | Firmware 3D icon/logo models (`assets/models`) and menu sprites (`assets/sprites`) |

## Adding a game

Games are written in Python, see [Writing a game in Python](https://github.com/GameTiger-console/micropython/blob/main/docs/python_api.md). A game runs from the microSD card without any change. To build one into [Python](https://github.com/GameTiger-console/micropython), see *Adding a built-in game* in its README.

## Regenerating sprites

The headers with sprites are generated from the source images. After changing those, run:

```bash
pip install -r tools/requirements.txt
python tools/sprite.py             # all sheets, or name the ones you need
```

### Icons and logos

`tools/models.py` builds the firmware's icons and logos (`settings`, `about`, `tiger`, `wordmark`) from cubes using `sdk/tools/objmodel.py` and writes OBJ files to `assets/models`. `sdk/tools/render_models.py` renders those with Blender, all with the same camera, tones, and black outline:

```bash
tools/render_icons.sh
```

Each separate program repository has its own `assets/models`, `tools/models.py`, and `tools/render_icons.sh` to generate its `assets/icon.png` and `assets/icon-large.png`.

An OBJ file can also be changed in Blender, but `models.py` overwrites it when it runs for that model.

### Fonts

`sdk/tools/font.py` converts the font files in `sdk/assets/fonts` to `sdk/assets/generated/fonts.h`, with smooth edges in 16 steps. To try another font in the menus, run it with `--smooth file.ttf`. The fonts are in the SDK, as the PC emulator uses them too, so commit a change there first, see its README. The functions for drawing text are in `firmware/src/engine/font.h`, and the colors and panels of the menus in `firmware/src/engine/theme.h`.

The older font *alphanumfont.h* has no generator script and is maintained by hand.

### Recordings for the README

`tools/record.py` records `docs/images/menu.gif` from the firmware in `build` on the [emulated chip](#checking-on-an-emulated-chip) (pass `--firmware build/GameTiger-full.uf2` to include the bundled programs). Build the firmware first and run `npm ci` in `tools/emulator`.

The GIFs of Python games and videos are recorded by `tools/record.py` in the [Python](https://github.com/GameTiger-console/micropython) and [Media](https://github.com/GameTiger-console/media) repositories.

`windows-95.gif` is not made by this script, as it needs an installed Windows. It shows the [PC emulator](https://github.com/GameTiger-console/x86#windows-95) on a computer, drawn as on the display of the console. The waiting times are cut, and the name and product ID of the owner are covered.

## Saved data

Settings and high scores are kept in the last 64 KB of the flash, which the build reserves (`SAVE_AREA_SIZE` in `sdk/gametiger.cmake`). Firmware and programs share them. To save a new setting, add a field with a default at the end of `Settings` in `sdk/src/engine/savedata.h`, and move the `sdk` of the firmware and of all programs to that version. Never remove or reorder fields. `SaveData` must keep `Settings` last.

Saves of Game Boy and NES games are on the microSD card, see below. The flash has space for 8 of them in front of that area (`GAME_SAVE_AREA_SIZE`), with up to 64 KB each. It is only used if the card fails during a game, and by firmware before saves were on the card. When such a game starts the next time, its save moves to the card. The code is in `sdk/src/engine/gamesave.cpp`.

## microSD card

`openStorage()` in `sdk/src/engine/storage.h` looks for a card. After that, files are read and written with [FatFs](https://elm-chan.org/fsw/ff/). The card must be formatted as FAT32 or FAT16. Cards over 32 GB usually come as exFAT, so format those as FAT32 first. The settings screen shows whether the card works.

The wires to the card cannot use the built-in SPI, so `sdbus.pio` drives them with a PIO block. Cards with a high speed mode run at 33 MHz, others at 22 MHz. After an error, the driver goes down to 16.6 MHz until the card is started again. On the V3 board, 33 MHz reads almost 4 MB per second in order. The tests replace `sdbus.cpp` with a simulated card.

### USB storage

*USB storage* in the settings shows the card as a drive on a connected computer, to copy games or to format it. Eject the drive there before leaving the screen. While it is open, the console reconnects its USB with one more interface (`firmware/src/drivers/usbstorage.cpp`). The log and `picotool` keep working.

### Programs made with the engine

[Python](https://github.com/GameTiger-console/micropython), the [Game Boy](https://github.com/GameTiger-console/gb-emu) and [NES](https://github.com/GameTiger-console/nes-emu) emulators and [Media](https://github.com/GameTiger-console/media) are separate programs as below, built from the engine of the SDK: `gametiger_app()` in `sdk/gametiger.cmake` links them to the slot, and `sdk/src/engine/appmain.cpp` is their main loop. Each has its own `registry.cpp`, with its first screen, usually a list of games from the card, and the icons of that list. Leaving that screen returns to the firmware. How each one works is in its README.

Games from the card share one path. A `CardGameKind` (`sdk/src/screens/cardgame.h`) describes a kind of file, `RomListScreen` lists the files, `RomCopy` (`sdk/src/engine/romstore.cpp`) copies the chosen one to the flash behind the program's own code, and the kind creates the `CardGame` that runs from there. Saves of emulated games are in the folder `saves` of the card, and in the flash if the card fails (`sdk/src/engine/cardsave.cpp`, `gamesave.cpp`).

*Start* on the home screen starts the last program with the note `APP_CONTINUE`, and the program then opens its last game, from `Settings::lastGame`. The firmware remembers the program in `Settings::lastApp`.

### Separate programs

Everything but the home screen and the settings is a program that runs without the firmware. The firmware knows none of them: each `.tiger` file in the folder `apps`, or at the top of the card, appears on the home screen with its own name, text, color and icon, sorted by name and before *Settings*. A file that cannot start appears with its file name and a question mark, and A tells why.

- The program is linked to 0x10200000, the slot for games from the card, and can have up to 4992 KB. Its first 256 bytes are the header in `sdk/src/engine/applink.h`, with a checksum, its name and the text for the page that shows the keys. The vector table follows. The entry for the home screen, an `AppInfo` with both icons, comes after the part that is copied, so that it does not take space in the slot.
- `firmware/src/screens/menuapps.cpp` reads the files when the home screen opens. It keeps the small icons of up to 16 programs in memory, and reads the large one of the selected program from the card.
- Choosing it copies the program to the slot, unless it is still there, and `AppScreen` shows its keys, or starts it at once if `app.json` has none. `APPSCREEN` in `registry.cpp` is the place of all programs on the home screen, and `Settings::lastApp` says which one was played last.
- To start it, the firmware leaves a note in a register of the watchdog and restarts the chip. The first line of `main` finds the note and jumps to the program (`sdk/src/drivers/program.cpp`), which sets up everything on its own.
- A program finds its files on the card itself. The PC emulator lists the images of disks in `x86/disks`. It starts itself again with the same note to come back to its list.
- To end, the program restarts the chip with another note, and the home screen opens with the program selected. Switching the console off and on always leads to the menu.
- The flash from 0x101c0000 to 0x10200000 is for the saves of these programs. The space after a program, up to `appSlotEnd` minus one 64 KB block (0x106d0000 on a lite firmware, or earlier when programs are bundled behind the slot), is also free while it runs, but the next program replaces it: the PC emulator keeps parts of its memory there, and the programs made with the engine keep their games there. They must not write anywhere else.

### Bundling programs in flash

`tools/bundle.py` packs the `.tiger` files listed in `apps.json` into a UF2 (`GameTiger-full.uf2`) so they work without an SD card. It places as many as fit into the free flash after the firmware (before `0x1017f000`), places the rest at the end of the slot (shrinking `slotEnd` on 64 KB boundaries), and writes the `AppBundle` table (`sdk/src/engine/applink.h`) at `0x1017f000`. The lite build (`GameTiger.uf2`) writes an empty table there. A `.tiger` file with the same name in `apps/` on the SD card overrides the bundled flash copy.

`sdk/tools/pack.py` makes a `.tiger` file from the binary of a program and its `app.json`, with the name, text, color, keys and icons, and `sdk/linker/pico_flash_region.ld` links a program to the slot. The SDK's README describes `app.json`.

Each program has its own repository under `GameTiger-console`: [micropython](https://github.com/GameTiger-console/micropython), [gb-emu](https://github.com/GameTiger-console/gb-emu), [nes-emu](https://github.com/GameTiger-console/nes-emu), [media](https://github.com/GameTiger-console/media), [doom](https://github.com/GameTiger-console/doom) (GPL-2.0), and [x86](https://github.com/GameTiger-console/x86). They do not need the firmware: each has the GameTiger SDK as its own `sdk` submodule. To build one, with the same `PICO_SDK_PATH` as the firmware:

```bash
git clone --recurse-submodules https://github.com/GameTiger-console/gb-emu
gb-emu/build.sh       # Writes gb-emu/build/gameboy.tiger
gb-emu/tests/run.sh   # Its tests, on the computer
```

Their repositories test them for each change, and a tag there publishes the `.tiger` file as a release. A change of the SDK reaches them only when their submodule `sdk` moves to it.
