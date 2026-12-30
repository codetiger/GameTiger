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

Clone the main repo, with its submodules. The firmware needs only `sdk`, the [GameTiger SDK](https://github.com/GameTiger-console/sdk) with the board, the driver for the card and the fonts, which it shares with the separate programs. `--recurse-submodules` also brings Doom and the PC emulator, and `git submodule update --init sdk` in a clone brings only the SDK.
```bash
git clone --recurse-submodules https://github.com/codetiger/GameTiger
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

Once the compilation is successful, a firmware file called *GameTiger.uf2* is generated in the *build* folder.
Power on the console by holding the *boot* button and copy *GameTiger.uf2* to the device.

Prebuilt firmware is available on the [releases page](https://github.com/codetiger/GameTiger/releases).

## Running the tests

They build the games, the engine and the screens for a computer, play every game, and find crashes, hangs and access outside of arrays. They also run on GitHub for each change.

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
D=../../apps/doom/build; TIGER=$D/doom.tiger npx tsx program.ts $D/out/src/doom_tiny.bin $D/out/src/doom_tiny.elf out "0.6:+S,0.7:-S,0.9:menu" 50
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
python tools/qemu/card.py card.img game.gb python/catch.py apps/doom/build/doom.tiger   # Makes a card, or adds files to it
python tools/qemu/console.py --card card.img --flash flash.bin                          # The console in a window
python tools/qemu/console.py --card card.img --script "4:menu,4.2:A,6:list" --out out   # Pictures, without a window
python tools/qemu/test.py                                                               # Compares the screens with tools/qemu/pictures
```

In the window, the keys are the arrows, X for A, Z for B, Return for Start and Backspace for Select. The file for `--flash` keeps the settings, scores and saves.

`test.py` takes less than a minute. It opens the menu, a Python script, a Game Boy and a NES game, Doom and a disk of a PC, and checks the pictures, the frame rate, a sound and saved progress. The pictures are not part of the repository: run `test.py --update` once with a firmware that works, and again after a change of the screens. Look at the new ones, as later runs compare with them. With `--out folder`, it saves what the display showed when a test failed.

QEMU does not copy how long the chip takes: slow code runs faster there than on the console. Use `tools/emulator` to measure time.

## Repository layout

| Folder | Contents |
|---|---|
| `firmware/src` | Drivers, engine and screens |
| `firmware/assets/generated` | Sprite headers, written by the scripts in `tools` |
| `firmware/third_party` | External code |
| `firmware/simulator` | Runs Python games in a window on a computer |
| `firmware/tests` | Tests that run on a computer |
| `python` | Games in Python, including the ones that are built in |
| `sdk` | Submodule from the [GameTiger SDK](https://github.com/GameTiger-console/sdk): board definition for the Pico SDK, pins, the format of separate programs, the driver for the card with FatFs, and the fonts |
| `apps` | Separate programs that the firmware starts, Doom and the PC emulator, as submodules |
| `tools` | Scripts for sprites, fonts, pictures, videos and recordings, the emulated chip, and the console in QEMU |
| `docs` | These guides, and the pictures of the README |
| `assets` | Source images and [Tiled](https://www.mapeditor.org) maps |
| `hardware` | PCB and case designs |

## Adding a game

All games are written in Python, see [Writing a game in Python](python_api.md). A game runs from the microSD card without any change to the firmware. To build one into the console:

1. Add the script to the folder `python`, and to `firmware/src/python/scripts.S` and `scripts.h`, and to `OBJECT_DEPENDS` in `firmware/CMakeLists.txt`. If it has [pictures](python_api.md#pictures), add its `.pic` file there as well.
2. Add an id at the end of `ScreenEnum` in `firmware/src/engine/screen.h`.
3. Add an entry with the id, name, icon index and levels at the end of `firmware/src/screens/registry.cpp`. The game then appears in the list below *Python*, in alphabetical order. During development, it can use the icon of another game.
4. Add the icon as a function in `tools/models.py`, which builds it from cubes. Then write its OBJ file and render it, see [below](#icons-and-logos), and list it at the end of `menuSpriteList` in `tools/sprite.py`. The sheets have space for 16 icons. For more, increase the sizes of `menuSprite` and `largeSprite` in `SHEETS`.
5. Add its rules and a player to `firmware/tests/python_test.cpp`.
6. For a GIF in the README, add a computer player to `tools/players` and an entry to `GAMES` in `tools/record.py`, see [below](#recordings-for-the-readme).

Built-in games run from the flash and need no card. Their high score and what they store with `save_data` are kept in the flash. Each game that uses `save_data` takes one of its 8 slots.

## Regenerating sprites

The headers with sprites are generated from the source images. After changing those, run:

```bash
pip install -r tools/requirements.txt
python tools/sprite.py             # all sheets, or name the ones you need
python tools/pictures.py python/ninja_frog.pictures
```

### Icons and logos

`tools/models.py` builds them from cubes and writes OBJ files to `assets/models`. `tools/render_models.py` renders those with Blender, all with the same camera, tones and black outline. The menu needs each icon in 48x48 and in 96x96 (`-large`):

```bash
python tools/models.py python
blender -b -P tools/render_models.py -- --output assets/sprites/menu python
python tools/sprite.py
```

The models of Doom and the PC emulator are here as well, but their icons belong to their repositories, in `assets/icon.png` and `assets/icon-large.png`. Render them to another folder and copy them there.

An OBJ file can also be changed in Blender, but `models.py` overwrites it when it runs for that model.

### Fonts

`sdk/tools/font.py` converts the font files in `sdk/assets/fonts` to `sdk/assets/generated/fonts.h`, with smooth edges in 16 steps. To try another font in the menus, run it with `--smooth file.ttf`. The fonts are in the SDK, as the PC emulator uses them too, so commit a change there first, see its README. The functions for drawing text are in `firmware/src/engine/font.h`, and the colors and panels of the menus in `firmware/src/engine/theme.h`.

The older font *alphanumfont.h* has no generator script and is maintained by hand.

### Recordings for the README

`tools/record.py` records the menus, the games, Doom and two videos as GIF files in `docs/images`. Run it after changing how they look:

```bash
python tools/record.py --videos folder    # All of them. Doom takes several minutes.
python tools/record.py menu 2048          # Only some
python tools/record.py python/catch.py --from 2 --to 8 --output /tmp
```

It needs `tools/requirements.txt`, and SDL2 for the [simulator](python_api.md), which runs the games. The computer players in `tools/players` press the keys: each file replaces the last line of the game with the same name. Which part of a game to record is in `GAMES` in the script.

The menus come from the firmware in the folder `build`, which runs on an [emulated chip](#checking-on-an-emulated-chip). So build it first, and run `npm ci` in `tools/emulator`. Doom runs there as well, from `apps/doom/build`, and shows its own demo.

The videos are not part of the repository. `--videos` is a folder with `bad_apple.gtv` and `big_buck_bunny.gtv`, and without it they are skipped. `tools/video_frames.cpp` unpacks them with the decoder of the firmware.

`windows-95.gif` is not made by this script, as it needs an installed Windows. It shows the [PC emulator](https://github.com/GameTiger-console/x86#windows-95) on a computer, drawn as on the display of the console. The waiting times are cut, and the name and product ID of the owner are covered.

## Saved data

Settings and high scores are kept in the last 64 KB of the flash, which the build reserves (`SAVE_AREA_SIZE` in `firmware/CMakeLists.txt`). To save a new setting, add a field with a default at the end of `Settings` in `firmware/src/engine/savedata.h`. Never remove or reorder fields. `SaveData` must keep `Settings` last.

Saves of Game Boy and NES games are on the microSD card, see below. The flash has space for 8 of them in front of that area (`GAME_SAVE_AREA_SIZE`), with up to 64 KB each. It is only used if the card fails during a game, and by firmware before saves were on the card. When such a game starts the next time, its save moves to the card. The code is in `firmware/src/engine/gamesave.cpp`.

## microSD card

`openStorage()` in `sdk/src/engine/storage.h` looks for a card. After that, files are read and written with [FatFs](https://elm-chan.org/fsw/ff/). The card must be formatted as FAT32 or FAT16. Cards over 32 GB usually come as exFAT, so format those as FAT32 first. The settings screen shows whether the card works.

The wires to the card cannot use the built-in SPI, so `sdbus.pio` drives them with a PIO block. Cards with a high speed mode run at 33 MHz, others at 22 MHz. After an error, the driver goes down to 16.6 MHz until the card is started again. On the V3 board, 33 MHz reads almost 4 MB per second in order. The tests replace `sdbus.cpp` with a simulated card.

### USB storage

*USB storage* in the settings shows the card as a drive on a connected computer, to copy games or to format it. Eject the drive there before leaving the screen. While it is open, the console reconnects its USB with one more interface (`firmware/src/drivers/usbstorage.cpp`). The log and `picotool` keep working.

### Game Boy games

Copy `.gb` and `.gbc` files to a folder called `roms` on the card, or to its top folder. In the menu, choose *Game Boy*. The console copies the chosen game to a part of the flash (`ROM_AREA_SIZE`), as it cannot run games from the card. Only the last game is kept there, and starting it again needs no copy. Games of up to 4 MB fit. They have no sound yet.

Saves are in the folder `saves`, as `.sav` files with the name of the game. Other emulators can use them too, and you can replace them with your own. Games with the same file name except for `.gb` and `.gbc` share a save. The console saves about a second after a game has changed its save memory, and when you leave the game by holding Select. Each save is first written to the hidden file `.journal`, so that a power cut does not damage it (`firmware/src/engine/cardsave.cpp`). If a save from the flash replaces a different one on the card, that one is kept as `.sav.old`.

The list is in `firmware/src/screens/romlistscreen.cpp`, and finding and copying games in `firmware/src/engine/romstore.cpp`. What is special about Game Boy files is in `firmware/src/screens/gameboygames.cpp`. To add another kind of game, write a similar file and add it to `registry.cpp`.

### NES games

Copy `.nes` files to the same folder, and choose *NES* in the menu. They have sound, and their saves end with `.nes.sav`. Hold Select to leave a game.

The cartridge types (*mappers*) 0, 1, 2, 3, 4, 7, 11, 28, 34, 66, 71 and 206 work, which most games use. The console shows a message for all others. Games for the slower European consoles run too fast, and some of them do not start.

The emulator is in `firmware/src/nes`, and does not use any other part of the firmware. It draws whole lines, with the scrolling and colors that were set when the line starts. So effects in the middle of a line are missing. To add a cartridge type, add it to `cartridge.cpp`: to the list `supported`, to `nesStartCartridge` and to `nesWriteCartridge`.

Its busiest functions run from the RAM. They share that memory with the ones of the Game Boy emulator, as only one of both runs at a time (`firmware/src/engine/overlay.h`). The larger one sets how much memory this takes, so `firmware/tests/memory.sh` can fail after `NES_CODE` gets larger than the code for the Game Boy.

### Videos

`tools/video.py` converts videos to `.gtv` files, and *Videos* in the menu plays them from the folder `videos`. They are too large for the flash, so `firmware/src/screens/videoscreen.cpp` reads them while they play. `firmware/src/engine/video.h` describes the format:

- Each packet has a picture and its part of the sound, as plain samples.
- A picture has blocks of 4x4 pixels, which are the same as before, or have one, two or four colors. The console draws them straight into the frame buffer, in about 3 ms.
- Every two seconds there is a key picture, which does not need the ones before it. Left and Right go to one of those.
- The sound sets the pace. Input with 30 pictures per second runs 0.5 % slower, so that each picture takes exactly two frames of the display. With 24 or 25, some take two frames and others three.

The converter keeps to `--rate`, 800 KB per second by default. It also follows how full the buffer of the console is, so that a picture never comes too late. If a slow card cannot keep up, convert with a lower rate. While paused, the buffer holds the pixels under the bar, as there is no other memory for them.

### Separate programs

A program that needs the whole console runs without the firmware, such as [Doom](https://github.com/GameTiger-console/doom) and the [PC emulator](https://github.com/GameTiger-console/x86). The firmware knows none of them: each `.tiger` file in the folder `apps`, or at the top of the card, appears on the home screen with its own name, text, color and icon, after *Videos* and sorted by name. A file that cannot start appears with its file name and a question mark, and A tells why.

- The program is linked to 0x10200000, the slot for games from the card, and can have up to 4992 KB. Its first 256 bytes are the header in `sdk/src/engine/applink.h`, with a checksum, its name and the text for the page that shows the keys. The vector table follows. The entry for the home screen, an `AppInfo` with both icons, comes after the part that is copied, so that it does not take space in the slot.
- `firmware/src/screens/menuapps.cpp` reads the files when the home screen opens. It keeps the small icons of up to 16 programs in memory, and reads the large one of the selected program from the card.
- Choosing it copies the program to the slot, unless it is still there, and `AppScreen` shows its keys. `APPSCREEN` in `registry.cpp` is the place of all programs on the home screen, and `Settings::lastTitle` says which one was played last.
- To start it, the firmware leaves a note in a register of the watchdog and restarts the chip. The first line of `main` finds the note and jumps to the program (`firmware/src/drivers/program.cpp`), which sets up everything on its own.
- A program finds its files on the card itself. The PC emulator lists the images of disks in `x86/disks`. It starts itself again with the same note to come back to its list.
- To end, the program restarts the chip with another note, and the home screen opens with the program selected. Switching the console off and on always leads to the menu.
- The flash from 0x101c0000 to 0x10200000 is for the saves of these programs. The space after a program, up to 0x106d0000, is also free while it runs, but the next game replaces it: the PC emulator keeps parts of its memory there. They must not write anywhere else.

`sdk/tools/pack.py` makes such a file from the binary of a program and its `app.json`, with the name, text, color, keys and icons, and `sdk/linker/pico_flash_region.ld` links a program to the slot. The SDK's README describes `app.json`.

Both programs have a repository of their own, which is a submodule here: [Doom](https://github.com/GameTiger-console/doom), under the GPL-2.0, in `apps/doom`, and the [PC emulator](https://github.com/GameTiger-console/x86) in `apps/x86`. They do not need the firmware: each has the GameTiger SDK as a submodule of its own, at the version it was tested with. To build them, with the same `PICO_SDK_PATH` as the firmware:

```bash
git submodule update --init --recursive apps/doom apps/x86
apps/doom/build.sh       # Writes apps/doom/build/doom.tiger
apps/x86/build.sh        # Writes apps/x86/build/x86.tiger
apps/x86/tests/run.sh    # The tests of the PC emulator, on the computer
```

Their repositories test them for each change, and a tag there publishes `doom.tiger` or `x86.tiger` as a release. A change of the SDK reaches them only when their submodule `sdk` moves to it.

### Python games

[Writing a game in Python](python_api.md) describes these for players and game authors. They use the same list and copy as Game Boy games, so the script is read from the flash and does not take memory.

`firmware/src/screens/pythonscreen.cpp` runs the game. It derives from `Game`, and passes each event on to the script. Python gets up to 56 KB from the heap for its stack, state and data, and gives it back at the end. The files in `firmware/src/python` start MicroPython and define the module `gametiger`. A script is read in parts, as reading it at once would take several times its size in memory. After adding a name (`MP_QSTR_...`) there, run `tools/micropython.sh`.

`firmware/simulator` builds the same files for a computer, with a window, its keyboard and plain files in place of the hardware. `tools/simulator.sh` builds and starts it. What only the list of games needs is in `pythongames.cpp`, so that the simulator does not need the SD card.
