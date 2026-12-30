# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

GameTiger is a handheld console: RP2040 at 266 MHz, 264 KB RAM, 8 MB flash, 320x240 ST7789 display, microSD card. This repository is its firmware, C++17 on the Pico SDK. It only has the home screen, *Settings* and *About*: everything else is a separate program (`.tiger`), each in its own repository of `GameTiger-console`, which the user copies to the card. Or a firmware brings them in its flash: `apps.json` lists their repositories, and `tools/bundle.py` puts their latest releases into `GameTiger-full.uf2`. The firmware has no other link to the programs, and builds alone. `docs/dev_guide.md` covers most parts in detail.

The programs of `apps.json`: `micropython` (Python and its games, `python.tiger`), `gb-emu` (Game Boy), `nes-emu` (NES), `media` (videos, *Media*), `doom` (GPL-2.0) and `x86` (the PC emulator). Their sources are next to this repository on this computer, as clones of their own, each with its README, `build.sh` and `tests/run.sh`.

## Building

```sh
export PICO_SDK_PATH=$PWD/pico-sdk     # the repo ignores pico-sdk/ and build/
cmake -S firmware -B build -DPICOTOOL_FORCE_FETCH_FROM_GIT=1
cmake --build build -j6
firmware/tests/memory.sh build/GameTiger.elf   # heap and flash budget, also checked by CI
cmake -S firmware -B build -DGAMETIGER_APPS=ON  # then each build also writes build/GameTiger-full.uf2
```

- The firmware needs the submodule `sdk`, the GameTiger SDK, from the repository `GameTiger-console/sdk`: the board, the drivers, the engine of screens (frame buffer, fonts, sound, saved data, lists of games from the card, `RomCopy`), `appmain.cpp` for programs, `pack.py`, `icons.py`, `memory.sh` and the linker script of the slot. If it is empty: `git submodule update --init sdk`. Each program has it too, as its own submodule. Commit changes of it in the submodule, push them to its repository, then commit the new pointer here and in each program that needs it. Its README says more.
- Always set `PICO_SDK_PATH` as above: the value from the user's shell can point to a folder that is gone. If `pico-sdk/` is missing: `git clone --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk && git -C pico-sdk submodule update --init --depth 1 lib/tinyusb`.
- The `PICOTOOL_FORCE_FETCH_FROM_GIT` option is needed because the installed `picotool` (2.0.0) is too old for this SDK. It is fine for flashing.
- `GameTiger.uf2` always writes an empty table of programs in the flash (a step of the build runs `tools/bundle.py` on it). `-DGAMETIGER_APPS=apps.json`, or `ON` for the one here, adds `GameTiger-full.uf2`. It fetches the latest releases each time, into `build/apps`, so it needs the network and releases of all programs in the list. Entries can name a `"release"`, or a local `"path"` to a `.tiger` file. `bundle.py` says how much of the slot is left for games.

## Tests

```sh
firmware/tests/run.sh               # the home screen, programs on it and in the flash, USB storage
firmware/tests/run.sh some-folder   # also saves screenshots (.ppm) and sounds there
sdk/tests/run.sh                    # the engine: card, lists, saves, sound, drawing
```

They run on the computer with address and undefined behavior sanitizers. `tests/host` in the SDK replaces drivers and SDK headers, for all of them. Several tests include `.cpp` files directly, so names of `static` functions and macros must not clash between those files. `run.sh` has no option for a single test: copy the compiler command of that test from it.

The scripts in `tools` need `pip install -r tools/requirements.txt`, best in a virtual environment, as the usual Python does not have these packages.

`python tools/record.py` records `docs/images/menu.gif` on `tools/emulator`. Give it `--firmware build/GameTiger-full.uf2` to show the programs too. The GIF files of the games and videos come from `tools/record.py` in the repositories of Python and Media.

## Flashing the console

Ask the user before flashing a build. The console is connected by USB and running the firmware:

```sh
ls /dev/cu.usbmodem*                        # find the port
stty -f /dev/cu.usbmodemXXXX 1200; sleep 4  # restarts it in boot mode
picotool info -a                            # check that it is the RP2040 with 8 MB flash
picotool load -v build/GameTiger.uf2 && picotool reboot
```

- Without a port, for example after a crash: hold *boot* while switching the console on, and start at `picotool info`.
- Loading replaces only the firmware, and with `GameTiger-full.uf2` also the programs in the flash. Settings, scores and saves stay. Never use `picotool erase`, or `load` with another address, without asking.
- Pipe the output of `picotool load` through `tail -c 300`, as its progress bars are long.
- The log of the firmware comes over the same USB port.

### Files on the microSD card

The user opens *Settings → USB storage* on the console, or puts the card into the computer. It then appears in `/Volumes` as a small FAT32 volume (last seen as `GAMES`). Check with `diskutil info` that it is the removable one, as other external disks can be connected.

| Folder on the card | Files |
|---|---|
| `python` | `.py` scripts, and `.game` files packed by `tools/pictures.py` of Python |
| `roms` | `.gb`, `.gbc`, `.nes` |
| `apps` | `.tiger` programs, such as `python.tiger`, `gameboy.tiger` and `doom.tiger`. Each appears on the home screen with its own name and icon, sorted by name. One with the name of a program in the flash replaces it. |
| `x86/disks` | `.img` and `.iso` images for the PC emulator, which lists them itself |
| `videos` | `.gtv` videos, converted by `tools/video.py` of Media |
| `saves` | Written by the console. Do not change. |

Use `cp -X` to avoid hidden `._` files, unmount and mount again before comparing with `cmp`, and `diskutil eject` at the end.

## Releasing

Pushing an annotated tag such as `v0.7.0` (message "GameTiger v0.7.0") makes `.github/workflows/build.yml` test, build and publish a release with `GameTiger.uf2`, and `GameTiger-full.uf2` with the latest releases of the programs in `apps.json`, so release those first. Push `main` first and wait until it passes. The release gets generated notes, so replace them with `gh release edit --notes-file`, in the style of the earlier ones. The programs have their own releases: a tag such as `v1.0.0` in the repository of a program publishes its `.tiger` file.

## Generated files

Do not edit these by hand:

- `firmware/assets/generated`: `tools/sprite.py`
- `sdk/assets/generated/fonts.h`: `sdk/tools/font.py`, in the submodule
- `assets/models` and `assets/sprites/menu`: `tools/models.py`, then `sdk/tools/render_models.py` in Blender (or `tools/render_icons.sh`). Each program repository has its own `assets/models`, `tools/models.py`, and `tools/render_icons.sh`.

## Architecture

`main.cpp` runs one `Screen` at a time, at the 59.7 frames per second of the Game Boy: `update`, keys, `draw`, send the changed lines. `screens/registry.cpp` lists the home screen: the entry of `APPSCREEN`, *Settings* and *About*. On the home screen (`screens/menuscreen.cpp`), the entry of `APPSCREEN` is replaced by the `.tiger` programs in the flash and on the card, each with the name and icons from its file (`screens/menuapps.cpp`).

**Separate programs** replace the firmware while they run. The firmware does not know them: the home screen copies the chosen `.tiger` file to the slot, from the card or from the flash, and `AppScreen` shows its keys, or starts it at once if it has none. Both sides start each other by restarting the chip with a note in a watchdog register: `sdk/src/engine/applink.h`, `sdk/src/drivers/program.cpp`. *Start* on the home screen starts the last program with `APP_CONTINUE`, and the program then opens its last game (`Settings::lastGame`). The firmware remembers the program in `Settings::lastApp`.

**Programs in the flash:** `AppBundle` in `sdk/src/engine/applink.h`, in the last 4 KB of the firmware's area, lists them. `tools/bundle.py` puts as many as fit behind the firmware, and the rest at the end of the slot, which then ends earlier (`appSlotEnd`). Programs keep to that end with their games and other data; this is why the format of `.tiger` files is version 3, and the firmware only starts that one.

**Programs made with the engine** (all but Doom and the PC emulator) call `gametiger_app()` from `sdk/gametiger.cmake`, and share the main loop of `sdk/src/engine/appmain.cpp`. Leaving their first screen goes back to the firmware. `RomCopy` (`sdk/src/engine/romstore.cpp`) copies their games behind them in the slot.

### Flash

| Address | Contents |
|---|---|
| 0x10000000 | Firmware, at most 1.5 MB, then programs that it brings, up to the table of them at 0x1017f000 |
| 0x10180000 | High scores of old firmware, taken over at the first start |
| 0x101c0000 | Saves of separate programs, 256 KB |
| 0x10200000 | Slot for the program from the card or the flash. Its last 64 KB block says which one is in it. A program copies its games behind its own code, and says which one in the block before. Behind the slot, more programs that the firmware brings. |
| 0x106e0000 | Saves of emulated games if the card fails, then settings, scores and progress in the last 64 KB |

### Things that break easily

- **RAM:** the heap must keep 220 KB, checked by `memory.sh`. New static data or code in the RAM makes it fail. The programs check their own heap.
- **Flash writes:** while the flash is erased or written, no core and no interrupt may run code or read data from it. Go through `drivers/saveflash.cpp`.
- **Saved data:** the numbers in `ScreenEnum` (`sdk/src/engine/screen.h`) index the saved scores of all programs, so only add at the end. The same is true for fields of `Settings`. Firmware and programs share these, so a change needs a new SDK in all of them.
- **The table of programs in the flash:** the firmware must end in front of 0x1017f000, and `bundle.py` has to match `applink.h`.
- **Data in the DMA and the interpolators:** code in assembly and 32-bit writes need aligned buffers, as the RP2040 stops on unaligned access. Tests on a computer do not notice this.

## Checking on an emulated chip

`tools/emulator` runs the real binaries on rp2040js and finds problems that the tests cannot, such as code that is too slow. The commands are in `docs/dev_guide.md` under *Checking on an emulated chip*. Run `npm ci` once. `TIME=<mangled name>` measures how long a function takes, which has to stay well below 16.7 ms per frame. `CARD=file` gives `firmware.ts` an image of a card. Results for speed are estimates: `firmware.ts` does not count the time that the display or the flash cache takes, and only `program.ts` (for a separate program) does. With `QUIET=1` no sound is played, so videos do not keep their pace.

## The console in QEMU

`python tools/qemu/test.py` uses the real firmware in `build` like a player, with the programs of `apps.json` on its cards, and compares its screens with `tools/qemu/pictures`, in less than a minute. It fetches the releases like `bundle.py`; `--program ../gb-emu/build/gameboy.tiger` takes a local build in place of the release with that name. A missing program skips its test. The test `bundle` starts a firmware with all programs in the flash. Run it after changes of screens, storage, drivers or separate programs. The pictures are only on this computer, ignored by git. `--update` stores new ones: look at them. `console.py` shows a window or runs a script, and `card.py` makes images of cards. It needs `emulator` (the repository `GameTiger-console/emulator`, built) next to this repository, see `docs/dev_guide.md`. Timing there is not that of the chip.

## Conventions

- Commit messages are one short sentence, such as "Add NES games from the microSD card".
- Commit no games or game data of others, also not in tests. `THIRD_PARTY.md` lists all external components. The firmware is MIT, and Doom is GPL-2.0, so no code may move from there into the firmware or the SDK.
