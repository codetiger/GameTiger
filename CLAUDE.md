# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

GameTiger is a handheld console: RP2040 at 266 MHz, 264 KB RAM, 8 MB flash, 320x240 ST7789 display, microSD card. The firmware is C++17 on the Pico SDK. It only has the home screen, *Settings* and *About*: everything else is a separate program (`.tiger`) on the card, each in its own repository and a submodule in `apps`. `docs/dev_guide.md` covers most parts in detail, and the README of each program the program.

| Submodule | Program | Repository |
|---|---|---|
| `apps/micropython` | `python.tiger`: Python games, built in or from the card, and the simulator. `docs/python_api.md` there is the API. | `GameTiger-console/micropython` |
| `apps/gb-emu` | `gameboy.tiger`: Game Boy and Game Boy Color games | `GameTiger-console/gb-emu` |
| `apps/nes-emu` | `nes.tiger`: NES games | `GameTiger-console/nes-emu` |
| `apps/media` | `media.tiger`: *Media*, which plays videos, and `tools/video.py` to convert them | `GameTiger-console/media` |
| `apps/doom` | `doom.tiger`, GPL-2.0 | `GameTiger-console/doom` |
| `apps/x86` | `x86.tiger`, the PC emulator | `GameTiger-console/x86` |

## Building

```sh
export PICO_SDK_PATH=$PWD/pico-sdk     # the repo ignores pico-sdk/ and build/
cmake -S firmware -B build -DPICOTOOL_FORCE_FETCH_FROM_GIT=1
cmake --build build -j6
firmware/tests/memory.sh build/GameTiger.elf   # heap and flash budget, also checked by CI
```

- The firmware needs the submodule `sdk`, the GameTiger SDK, from the repository `GameTiger-console/sdk`: the board, the drivers, the engine of screens (frame buffer, fonts, sound, saved data, lists of games from the card, `RomCopy`), `appmain.cpp` for programs, `pack.py`, `icons.py`, `memory.sh` and the linker script of the slot. If it is empty: `git submodule update --init sdk`. Each program has it too, as its own submodule. Commit changes of it in the submodule, push them to its repository, then move the `sdk` of each program to it, and commit the new pointers here. Its README says more.
- Always set `PICO_SDK_PATH` as above: the value from the user's shell can point to a folder that is gone. If `pico-sdk/` is missing: `git clone --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk && git -C pico-sdk submodule update --init --depth 1 lib/tinyusb`.
- The `PICOTOOL_FORCE_FETCH_FROM_GIT` option is needed because the installed `picotool` (2.0.0) is too old for this SDK. It is fine for flashing.
- Programs: run `git submodule update --init --recursive apps/<name>` first. `apps/<name>/build.sh` writes `apps/<name>/build/<file>.tiger`, and `apps/<name>/tests/run.sh` runs its tests. Both need the same `PICO_SDK_PATH`, and Doom and the PC emulator `CMAKE_OPTIONS="-DPICOTOOL_FORCE_FETCH_FROM_GIT=1"`. The CI of each repository tests and builds it, checks its heap, and publishes a release for a tag; the CI here does not. Commit changes in the submodule, push them to its repository, and then commit the new pointer here.

## Tests

```sh
firmware/tests/run.sh               # the home screen, programs on it, USB storage
firmware/tests/run.sh some-folder   # also saves screenshots (.ppm) and sounds there
sdk/tests/run.sh                    # the engine: card, lists, saves, sound, drawing
apps/<name>/tests/run.sh            # each program
```

They run on the computer with address and undefined behavior sanitizers. `tests/host` in the SDK replaces drivers and SDK headers, for all of them. Several tests include `.cpp` files directly, so names of `static` functions and macros must not clash between those files. `run.sh` has no option for a single test: copy the compiler command of that test from it.

`apps/micropython/tools/simulator.sh apps/micropython/games/catch.py` plays a Python game in a window (needs SDL2). Add `--level 2` or `--picture out.bmp 3` for a picture after 3 seconds.

The scripts in `tools` need `pip install -r tools/requirements.txt`, best in a virtual environment, as the usual Python does not have these packages.

`python tools/record.py [name ...]` records the GIF files of the README with the simulator of `apps/micropython` and `tools/emulator`, see `docs/dev_guide.md`. Doom takes about 3 minutes, and the videos need `--videos folder`, as they are not in the repository.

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
| `python` | `.py` scripts, and `.game` files packed by `tools/pictures.py` of `apps/micropython` |
| `roms` | `.gb`, `.gbc`, `.nes` |
| `apps` | `.tiger` programs, such as `python.tiger`, `gameboy.tiger` and `doom.tiger`. Each appears on the home screen with its own name and icon, sorted by name. |
| `x86/disks` | `.img` and `.iso` images for the PC emulator, which lists them itself |
| `videos` | `.gtv` videos, converted by `tools/video.py` of `apps/media` |
| `saves` | Written by the console. Do not change. |

Use `cp -X` to avoid hidden `._` files, unmount and mount again before comparing with `cmp`, and `diskutil eject` at the end.

## Releasing

Pushing an annotated tag such as `v0.7.0` (message "GameTiger v0.7.0") makes `.github/workflows/build.yml` test, build and publish a release with `GameTiger.uf2`. Push `main` first and wait until it passes. The release gets generated notes, so replace them with `gh release edit --notes-file`, in the style of the earlier ones. The programs have their own releases: a tag such as `v1.0.0` in the repository of a program publishes its `.tiger` file.

## Generated files

Do not edit these by hand:

- `firmware/assets/generated`: `tools/sprite.py`
- `sdk/assets/generated/fonts.h`: `sdk/tools/font.py`, in the submodule
- `assets/models` and `assets/sprites/menu`: `tools/models.py`, then `tools/render_models.py` in Blender
- `assets/generated/listSprite.h` of each program: `sdk/tools/icons.py`, see the program's README
- `apps/micropython/games/*.pic`: `tools/pictures.py` there
- `apps/micropython/third_party/micropython`: `tools/micropython.sh` there. Run it after adding any `MP_QSTR_` name in `src/python`.
- `apps/doom/rp2040-doom.patch`: the `git diff` of `apps/doom/build/rp2040-doom`. `build.sh` resets that folder to the patch, so save changes first. Commit changes of Doom in the submodule, push them to its repository, and then commit the new pointer of `apps/doom` here.

## Architecture

`main.cpp` runs one `Screen` at a time, at the 59.7 frames per second of the Game Boy: `update`, keys, `draw`, send the changed lines. `screens/registry.cpp` lists the home screen: the entry of `APPSCREEN`, *Settings* and *About*. On the home screen (`screens/menuscreen.cpp`), the entry of `APPSCREEN` is replaced by the `.tiger` programs on the card, each with the name and icons from its file (`screens/menuapps.cpp`).

**Separate programs** replace the firmware while they run. The firmware does not know them: the home screen copies the chosen `.tiger` file to the slot, and `AppScreen` shows its keys, or starts it at once if it has none. Both sides start each other by restarting the chip with a note in a watchdog register: `sdk/src/engine/applink.h`, `sdk/src/drivers/program.cpp`. *Start* on the home screen starts the last program with `APP_CONTINUE`, and the program then opens its last game (`Settings::lastGame`). The firmware remembers the program in `Settings::lastApp`.

**Programs made with the engine** (all but Doom and the PC emulator) call `gametiger_app()` from `sdk/gametiger.cmake`, and share the main loop of `sdk/src/engine/appmain.cpp`. Each has its own `registry.cpp`, whose first entry is its start screen, usually a list of games from the card, and `icons.cpp` with the icons of that list. Leaving the first screen goes back to the firmware. Games from the card share one path: a `CardGameKind` (`sdk/src/screens/cardgame.h`) describes a kind of file, `RomListScreen` lists the files, `RomCopy` (`sdk/src/engine/romstore.cpp`) copies the chosen one to the flash behind the program itself, and the kind creates the `CardGame` that runs from there. Built-in Python games and videos skip the copy.

### Flash

| Address | Contents |
|---|---|
| 0x10000000 | Firmware, at most 1.5 MB |
| 0x10180000 | High scores of old firmware, taken over at the first start |
| 0x101c0000 | Saves of separate programs, 256 KB |
| 0x10200000 | Slot for the program from the card. Its last 64 KB block says which one is in it. A program copies its games behind its own code, and says which one in the block before. |
| 0x106e0000 | Saves of emulated games if the card fails, then settings, scores and progress in the last 64 KB |

### Things that break easily

- **RAM:** the heap must keep 220 KB, in the firmware and in each program, checked by `memory.sh` in their CI. New static data or code in the RAM can make it fail, above all in the Game Boy emulator and Python.
- **Overlays:** in a program, `OVERLAY_CODE` puts code into the RAM for the whole time (`sdk/src/engine/overlay.h`), so it counts against the heap.
- **Flash writes:** while the flash is erased or written, no core and no interrupt may run code or read data from it. Go through `drivers/saveflash.cpp`.
- **Videos:** a picture only stores changes, so nothing may draw over a playing video without restoring the pixels. `isFullScreen` keeps the battery icon away. The format is in `src/engine/video.h` of Media (`apps/media`), and its `tools/video.py` has to match it, as well as `SAMPLE_RATE` and `FRAME_TIME_US`.
- **Saved data:** the numbers in `ScreenEnum` (`sdk/src/engine/screen.h`) index the saved scores of all programs, so only add at the end. The same is true for fields of `Settings`. Firmware and programs share these, so a change needs a new SDK in all of them.
- **Data in the DMA and the interpolators:** code in assembly and 32-bit writes need aligned buffers, as the RP2040 stops on unaligned access. Tests on a computer do not notice this.

## Checking on an emulated chip

`tools/emulator` runs the real binaries on rp2040js and finds problems that the tests cannot, such as code that is too slow. The commands are in `docs/dev_guide.md` under *Checking on an emulated chip*. Run `npm ci` once. `TIME=<mangled name>` measures how long a function takes, which has to stay well below 16.7 ms per frame. `CARD=file` gives `firmware.ts` an image of a card. Results for speed are estimates: `firmware.ts` does not count the time that the display or the flash cache takes, and only `program.ts` (for Doom) does. With `QUIET=1` no sound is played, so videos do not keep their pace.

## The console in QEMU

`python tools/qemu/test.py` uses the real firmware in `build` like a player, with the programs built in `apps/*/build` on its cards, and compares its screens with `tools/qemu/pictures`, in less than a minute. A program that was not built is skipped. Run it after changes of screens, storage, drivers or separate programs. The pictures are only on this computer, ignored by git. `--update` stores new ones: look at them. `console.py` shows a window or runs a script, and `card.py` makes images of cards. It needs `emulator` (the repository `GameTiger-console/emulator`, built) next to this repository, see `docs/dev_guide.md`. Timing there is not that of the chip.

## Conventions

- Commit messages are one short sentence, such as "Add NES games from the microSD card".
- Commit no games or game data of others, also not in tests. `THIRD_PARTY.md` lists all external components. The firmware is MIT, and `apps/doom` is GPL-2.0, so no code may move from there into the firmware or the SDK.
