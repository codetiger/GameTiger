# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

GameTiger is a handheld console: RP2040 at 266 MHz, 264 KB RAM, 8 MB flash, 320x240 ST7789 display, microSD card. The firmware is C++17 on the Pico SDK, and the games are Python scripts that run in MicroPython. `docs/dev_guide.md` covers most parts in detail, `docs/python_api.md` the API for games, and `apps/doom/README.md` the Doom port.

## Building

```sh
export PICO_SDK_PATH=$PWD/pico-sdk     # the repo ignores pico-sdk/ and build/
cmake -S firmware -B build -DPICOTOOL_FORCE_FETCH_FROM_GIT=1
cmake --build build -j6
firmware/tests/memory.sh build/GameTiger.elf   # heap and flash budget, also checked by CI
```

- The firmware needs the submodule `sdk`, the GameTiger SDK, from the repository `GameTiger-console/sdk`: the board, pins, `applink.h`, the driver for the card (`sdbus`, `sdcard`, `storage`), FatFs, the fonts, `pack.py` and the linker script of the slot. If it is empty: `git submodule update --init sdk`. Doom and the PC emulator have it too, as their own submodule. Commit changes of it in the submodule, push them to its repository, and then commit the new pointer of `sdk` here. Its README says more.
- Always set `PICO_SDK_PATH` as above: the value from the user's shell can point to a folder that is gone. If `pico-sdk/` is missing: `git clone --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk && git -C pico-sdk submodule update --init --depth 1 lib/tinyusb`.
- The `PICOTOOL_FORCE_FETCH_FROM_GIT` option is needed because the installed `picotool` (2.0.0) is too old for this SDK. It is fine for flashing.
- Doom: `apps/doom` is a submodule from the repository `GameTiger-console/doom`, so run `git submodule update --init --recursive apps/doom` first. `apps/doom/build.sh` writes `apps/doom/build/doom.tiger`. It needs the same `PICO_SDK_PATH`, and `CMAKE_OPTIONS="-DPICOTOOL_FORCE_FETCH_FROM_GIT=1"`.
- PC emulator: `apps/x86` is a submodule from the repository `GameTiger-console/x86`, so run `git submodule update --init --recursive apps/x86` first. `apps/x86/build.sh` writes `apps/x86/build/x86.tiger`, and `apps/x86/tests/run.sh` runs its tests. It builds the driver for the card, storage and FatFs from its own submodule `sdk`, and the CI of this repository does not test it. Commit its changes in the submodule, push them to its repository, and then commit the new pointer of `apps/x86` here.

## Tests

```sh
firmware/tests/run.sh               # everything, under a minute
firmware/tests/run.sh some-folder   # also saves screenshots (.ppm) and sounds there
```

They run on the computer with address and undefined behavior sanitizers. `run.sh` has no option for a single test: copy the compiler command of that test from it. For example, from `firmware/`:

```sh
c++ -std=c++17 -O1 -g -Wall -fsanitize=address,undefined -Isrc tests/nes_test.cpp src/nes/*.cpp -o /tmp/nes_test && /tmp/nes_test
```

`romlist_test.cpp` (the card, all lists of games, videos) needs FatFs, which is C, and takes a few more steps:

```sh
D="-DFF_USE_MKFS=1 -DSAVE_AREA_SIZE=65536 -DGAME_SAVE_AREA_SIZE=1114112 -DROM_AREA_SIZE=5111808"
cc -O1 -g -DFF_USE_MKFS=1 -c ../sdk/third_party/fatfs/ff.c -o /tmp/ff.o
cc -O1 -g -DFF_USE_MKFS=1 -c ../sdk/third_party/fatfs/ffunicode.c -o /tmp/ffunicode.o
sh -c "c++ -std=c++17 -O1 -g -Wall -fsanitize=address,undefined $D -Itests/host -Isrc -Iassets -Ithird_party -I../sdk/src -I../sdk/assets -I../sdk/third_party \
    tests/romlist_test.cpp ../sdk/src/drivers/sdcard.cpp ../sdk/src/engine/storage.cpp /tmp/ff.o /tmp/ffunicode.o -o /tmp/romlist_test" && /tmp/romlist_test
```

`tests/host` replaces drivers and SDK headers. Several tests include `.cpp` files of the firmware directly, so names of `static` functions and macros must not clash between those files.

`tools/simulator.sh python/catch.py` plays a Python game in a window (needs SDL2). Add `--level 2` or `--picture out.bmp 3` for a picture after 3 seconds.

The scripts in `tools` need `pip install -r tools/requirements.txt`, best in a virtual environment, as the usual Python does not have these packages.

`python tools/record.py [name ...]` records the GIF files of the README with the simulator and `tools/emulator`, see `docs/dev_guide.md`. Doom takes about 3 minutes, and the videos need `--videos folder`, as they are not in the repository.

## Flashing the console

Ask the user before flashing a build. The console is connected by USB and running the firmware:

```sh
ls /dev/cu.usbmodem*                        # find the port
stty -f /dev/cu.usbmodemXXXX 1200; sleep 4  # restarts it in boot mode
picotool info -a                            # check that it is the RP2040 with 8 MB flash
picotool load -v build/GameTiger.uf2 && picotool reboot
```

- Without a port, for example after a crash: hold *boot* while switching the console on, and start at `picotool info`.
- Loading replaces only the firmware. Settings, scores and saves stay. Never use `picotool erase`, or `load` with another address, without asking.
- Pipe the output of `picotool load` through `tail -c 300`, as its progress bars are long.
- The log of the firmware comes over the same USB port.

### Files on the microSD card

The user opens *Settings → USB storage* on the console, or puts the card into the computer. It then appears in `/Volumes` as a small FAT32 volume (last seen as `GAMES`). Check with `diskutil info` that it is the removable one, as other external disks can be connected.

| Folder on the card | Files |
|---|---|
| `python` | `.py` scripts, and `.game` files packed by `tools/pictures.py` |
| `roms` | `.gb`, `.gbc`, `.nes` |
| `apps` | `.tiger` programs such as `doom.tiger` and `x86.tiger`. Each appears on the home screen with its own name and icon. |
| `x86/disks` | `.img` and `.iso` images for the PC emulator, which lists them itself |
| `videos` | `.gtv` videos, converted by `tools/video.py` |
| `saves` | Written by the console. Do not change. |

Use `cp -X` to avoid hidden `._` files, unmount and mount again before comparing with `cmp`, and `diskutil eject` at the end.

## Releasing

Pushing an annotated tag such as `v0.7.0` (message "GameTiger v0.7.0") makes `.github/workflows/build.yml` test, build and publish a release with `GameTiger.uf2`. Push `main` first and wait until it passes. The release gets generated notes, so replace them with `gh release edit --notes-file`, in the style of the earlier ones. `doom.tiger` and `x86.tiger` have their own releases: a tag such as `v1.0.0` in the repository of Doom or of the PC emulator publishes one.

## Generated files

Do not edit these by hand:

- `firmware/assets/generated`: `tools/sprite.py`
- `sdk/assets/generated/fonts.h`: `sdk/tools/font.py`, in the submodule
- `assets/models` and `assets/sprites/menu`: `tools/models.py`, then `tools/render_models.py` in Blender
- `python/*.pic`: `tools/pictures.py`
- `firmware/third_party/micropython`: `tools/micropython.sh`. Run it after adding any `MP_QSTR_` name in `firmware/src/python`.
- `apps/doom/rp2040-doom.patch`: the `git diff` of `apps/doom/build/rp2040-doom`. `build.sh` resets that folder to the patch, so save changes first. Commit changes of Doom in the submodule, push them to its repository, and then commit the new pointer of `apps/doom` here.

## Architecture

`main.cpp` runs one `Screen` at a time, at the 59.7 frames per second of the Game Boy: `update`, keys, `draw`, send the changed lines. `screens/registry.cpp` lists all screens. The first `homeScreenCount` entries are the home screen, and the rest are built-in Python games that appear in the list below *Python*. On the home screen (`screens/menuscreen.cpp`), the entry of `APPSCREEN` is replaced by the `.tiger` programs on the card, each with the name and icons from its file (`screens/menuapps.cpp`).

**Games from the card** share one path. A `CardGameKind` (`screens/cardgame.h`, one each in `pythongames.cpp`, `gameboygames.cpp`, `nesgames.cpp`, `videofiles.cpp`) describes a kind of file. `RomListScreen` lists the files, `RomCopy` (`engine/romstore.cpp`) copies the chosen one to a single slot in the flash, and the kind creates the `CardGame` that runs from there. Built-in Python games skip the copy, as their scripts are part of the firmware (`python/scripts.S`). Videos skip it as well: their kind has `createFromFile`, and `VideoScreen` reads the file while it plays.

**Python games** run in `PythonScreen`, which passes the events of `Game` (pause, end screen, high scores) on to the script. The module `gametiger` is in `firmware/src/python/modgametiger.c`. Python has its own stack, as the usual one has only a few KB.

**Separate programs** such as Doom replace the firmware while they run. The firmware does not know them: the home screen copies the chosen `.tiger` file to the slot, and `AppScreen` shows its keys. Both sides start each other by restarting the chip with a note in a watchdog register: `sdk/src/engine/applink.h`, `drivers/program.cpp`.

### Flash

| Address | Contents |
|---|---|
| 0x10000000 | Firmware, at most 1.5 MB |
| 0x10180000 | High scores of old firmware, taken over at the first start |
| 0x101c0000 | Saves of separate programs, 256 KB |
| 0x10200000 | Slot for the game from the card. Its last 64 KB block says which one is in it. |
| 0x106e0000 | Saves of emulated games if the card fails, then settings, scores and progress in the last 64 KB |

### Things that break easily

- **RAM:** the heap must keep 220 KB, and there are only a few hundred bytes to spare. New static data or code in the RAM makes `memory.sh` fail.
- **Overlays:** the fast code of the Game Boy and NES emulators shares the same RAM (`engine/overlay.h`). Only one may be loaded, and nothing else may call it.
- **Flash writes:** while the flash is erased or written, no core and no interrupt may run code or read data from it. Go through `drivers/saveflash.cpp`.
- **Videos:** a picture only stores changes, so nothing may draw over a playing video without restoring the pixels. `isFullScreen` keeps the battery icon away. The format is in `engine/video.h`, and `tools/video.py` has to match it, as well as `SAMPLE_RATE` and `FRAME_TIME_US`.
- **Saved data:** the numbers in `ScreenEnum` index the saved scores, so only add at the end. The same is true for fields of `Settings`.
- **Data in the DMA and the interpolators:** code in assembly and 32-bit writes need aligned buffers, as the RP2040 stops on unaligned access. Tests on a computer do not notice this.

## Checking on an emulated chip

`tools/emulator` runs the real binaries on rp2040js and finds problems that the tests cannot, such as code that is too slow. The commands are in `docs/dev_guide.md` under *Checking on an emulated chip*. Run `npm ci` once. `TIME=<mangled name>` measures how long a function takes, which has to stay well below 16.7 ms per frame. `CARD=file` gives `firmware.ts` an image of a card. Results for speed are estimates: `firmware.ts` does not count the time that the display or the flash cache takes, and only `program.ts` (for Doom) does. With `QUIET=1` no sound is played, so videos do not keep their pace.

## The console in QEMU

`python tools/qemu/test.py` uses the real firmware in `build` like a player, and compares its screens with `tools/qemu/pictures`, in less than a minute. Run it after changes of screens, storage, drivers or separate programs. The pictures are only on this computer, ignored by git. `--update` stores new ones: look at them. `console.py` shows a window or runs a script, and `card.py` makes images of cards. It needs `emulator` (the repository `GameTiger-console/emulator`, built) next to this repository, see `docs/dev_guide.md`. Timing there is not that of the chip.

## Conventions

- Commit messages are one short sentence, such as "Add NES games from the microSD card".
- Commit no games or game data of others, also not in tests. `THIRD_PARTY.md` lists all external components. The firmware is MIT, and `apps/doom` is GPL-2.0, so no code may move from there into the firmware.
