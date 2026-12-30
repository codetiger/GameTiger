<p align="center">
    <img src="docs/images/tiger.png" alt="Tiger" width="200">
</p>
<p align="center">
    <img src="docs/images/gametiger.png" alt="GameTiger" width="300">
</p>

<p align="center">
    An open source handheld console with an RP2040, on a circuit board designed from scratch.<br>
    Write your own games in Python and play them from a microSD card, without a compiler.
</p>

<p align="center">
    <img src="docs/images/console-menu.jpg" alt="GameTiger Console with the home screen" width="48%">
    <img src="docs/images/console-splash.jpg" alt="GameTiger Console with the start screen" width="48%">
</p>

## Features
* Programs from the microSD card, each with its own icon on the home screen. Drop a `.tiger` file on the card, and it appears.
* [Python](https://github.com/GameTiger-console/micropython) with six games, and your own [games in Python](https://github.com/GameTiger-console/micropython/blob/main/docs/python_api.md), with sound, music, effects, physics, pictures and saved progress
* Game Boy, Game Boy Color and NES games from the microSD card, with saves that other emulators can use: the [Game Boy](https://github.com/GameTiger-console/gb-emu) and [NES](https://github.com/GameTiger-console/nes-emu) emulators
* [Doom](https://github.com/GameTiger-console/doom)
* A [PC emulator](https://github.com/GameTiger-console/x86) with an i686 processor and 512 MB of memory, for systems such as MS-DOS, Windows 95 and Alpine Linux, with a keyboard and a mouse on the screen
* Videos in color and full screen with sound, straight from the card, with [Media](https://github.com/GameTiger-console/media)
* The card appears as a drive on your computer over USB
* A simulator to write and try Python games without the console

<p align="center">
    <img src="docs/images/menu.gif" alt="Start screen and menus of the GameTiger Console" width="320">
</p>

## Games
They come with [Python](https://github.com/GameTiger-console/micropython), and are written in it, so you can change them.

|   |   |
|---|---|
| Blocks | Garden Snake |
| ![Blocks](/docs/images/blocks.gif) | ![Garden Snake](/docs/images/garden-snake.gif) |
| 2048 | Minesweeper |
| ![2048](/docs/images/2048.gif) | ![Minesweeper](/docs/images/minesweeper.gif) |
| Ninja Frog | Tic Tac Toe |
| ![Ninja Frog](/docs/images/ninja-frog.gif) | ![Tic Tac Toe](/docs/images/tic-tac-toe.gif) |

## Doom and videos
[Doom](https://github.com/GameTiger-console/doom) runs here with its built-in demo. [Media](#videos) shows any video after a conversion.

| Doom | Bad Apple!! | Big Buck Bunny |
|---|---|---|
| ![Doom](/docs/images/doom.gif) | ![Bad Apple!!](/docs/images/bad-apple.gif) | ![Big Buck Bunny](/docs/images/big-buck-bunny.gif) |

These are not included, except for the shareware version of Doom in `doom.tiger`. *Big Buck Bunny* is © 2008 [Blender Foundation](https://peach.blender.org), [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). *Bad Apple!!* is a shadow animation by Anira to the song by Alstroemeria Records, from the world of *Touhou Project* by ZUN.

## PC emulator
The [PC emulator](https://github.com/GameTiger-console/x86) starts systems from images on the microSD card. This is Windows 95 on the console, while it starts and with Paint:

<p align="center">
    <img src="docs/images/console-windows-95.jpg" alt="GameTiger Console with the start screen of Windows 95" width="48%">
    <img src="docs/images/console-windows-95-paint.jpg" alt="GameTiger Console with Paint in Windows 95" width="48%">
</p>

And this is a recording, from the start to the properties of *My Computer* and the shutdown:

<p align="center">
    <img src="docs/images/windows-95.gif" alt="Windows 95 in the PC emulator" width="320">
</p>

The recording was made with the same emulator on a computer, and is much faster than the console, where the start takes about 10 minutes by calculation. Small systems such as MS-DOS are ready in seconds. Windows is not included: you need your own copy and license.

## Getting started

### Install the firmware
1. Download `GameTiger-full.uf2` (includes all programs below in flash, so no card is needed for them) or `GameTiger.uf2` (lite: only the home screen, *Settings* and *About*, loading `.tiger` programs from the card) from the [latest release](https://github.com/GameTiger-console/firmware/releases/latest).
2. Connect the console to your computer by USB, and switch it on while holding the *Boot* button. It appears as a drive.
3. Copy the file to that drive. The console then starts by itself.

Updates work in the same way, and keep your settings and high scores. With `GameTiger-full.uf2`, copying a newer `.tiger` file to `apps` on the card overrides the bundled copy.

### Prepare a microSD card
The card has to be formatted as FAT32 or FAT16. Cards over 32 GB usually come as exFAT, so format those as FAT32 first. Then create these folders:

| Folder | Files |
|---|---|
| `python` | Python games: `.py`, or `.game` with pictures |
| `roms` | Game Boy and NES games: `.gb`, `.gbc`, `.nes` |
| `apps` | Programs, which appear on the home screen with their own icons. Take the `.tiger` files that you want from the latest releases below. |
| `videos` | Videos: `.gtv`, see [below](#videos) |
| `x86/disks` | Disks and CDs of PCs: `.img` and `.iso`, such as MS-DOS, Windows 95 or Alpine Linux, for the [PC emulator](https://github.com/GameTiger-console/x86) |

The programs:

| File | Program | Release |
|---|---|---|
| `python.tiger` | Python, with six games | [micropython](https://github.com/GameTiger-console/micropython/releases/latest) |
| `gameboy.tiger` | Game Boy and Game Boy Color games from `roms` | [gb-emu](https://github.com/GameTiger-console/gb-emu/releases/latest) |
| `nes.tiger` | NES games from `roms` | [nes-emu](https://github.com/GameTiger-console/nes-emu/releases/latest) |
| `media.tiger` | Media: videos from `videos`, and later photos and audio | [media](https://github.com/GameTiger-console/media/releases/latest) |
| `doom.tiger` | Doom, with the shareware episode | [doom](https://github.com/GameTiger-console/doom/releases/latest) |
| `x86.tiger` | PC emulator, with disks from `x86/disks` | [x86](https://github.com/GameTiger-console/x86/releases/latest) |

Without any of them, the home screen has only *Settings* and *About*. The console creates the folder `saves` on its own. To copy files without taking the card out, choose *USB storage* in the settings. No Game Boy or NES games are included.

### Controls

| Key | Menus | Built-in and Python games | Game Boy and NES games |
|---|---|---|---|
| Arrows | Move | Depends on the game | Arrows |
| A | Open | Depends on the game | A |
| B | Back | Depends on the game | B |
| Start | Play the last game of the last program, on the home screen | Pause | Start |
| Select | | Leave the game | Select. Hold it to leave the game |

Doom has [its own keys](https://github.com/GameTiger-console/doom#playing).

### Videos
[Media](https://github.com/GameTiger-console/media) plays its own video format. Its `tools/video.py` converts any file that [ffmpeg](https://ffmpeg.org) can read, and also needs `numpy`:

```bash
python tools/video.py movie.mp4      # in the repository of Media, writes movie.gtv
```

Copy the result to the folder `videos` on the card, and choose *Media* on the home screen. Black bars fill the rest of the screen if the shape is different, or use `--fill` to cut off the sides. A minute takes up to 48 MB, and much less for drawings and calm scenes.

A or Start pauses, Left and Right move by 10 seconds, and B or Select goes back.

### Known limits
* Game Boy and Game Boy Color games have no sound yet. NES games do.
* Game Boy games can have up to 4 MB, and most but not all [types of NES cartridges](docs/dev_guide.md#nes-games) work.

## Write your own game
A game is a single Python file on the microSD card. Start with [Writing a game in Python](https://github.com/GameTiger-console/micropython/blob/main/docs/python_api.md), and try it in the simulator of the [Python repository](https://github.com/GameTiger-console/micropython):

```bash
tools/simulator.sh games/catch.py
```

## Hardware

| | |
|---|---|
| Processor | RP2040 at 266 MHz, with 264 KB of RAM |
| Flash | 8 MB |
| Display | 320 x 240 pixels, ST7789 |
| Keys | Four arrows, A, B, Start and Select |
| Sound | Speaker with a PAM8302A amplifier |
| Storage | microSD card |
| Power | USB-C, or a lithium battery that charges over USB |

<p align="center">
    <img src="docs/images/pcb-back.jpeg" alt="Back of the circuit board" width="40%">
</p>

* [Schematic](https://github.com/GameTiger-console/hardware/blob/v3/docs/GameTigerSchematic.pdf)
* [Circuit board](https://github.com/GameTiger-console/hardware/tree/v3), made with KiCad, in the repository [hardware](https://github.com/GameTiger-console/hardware)
* [Case](https://github.com/GameTiger-console/case/tree/v3), for 3D printing or cutting, in the repository [case](https://github.com/GameTiger-console/case)

The files above are for V3, which gets no more hardware changes. The next version, [V4](https://github.com/GameTiger-console/hardware) with an RP2350, is in development: its board has not been built or tested yet.

Video of the current version, V3:

[![Video of GameTiger V3](https://img.youtube.com/vi/j1MeKHOfR0Q/0.jpg)](https://youtu.be/j1MeKHOfR0Q)

## For developers
The firmware is written in C++ with the Pico SDK. It has the home screen, *Settings* and *About*, and starts `.tiger` programs from the flash or the card. The programs share the drivers and the engine of the [GameTiger SDK](https://github.com/GameTiger-console/sdk), and each lives in its own repository under `GameTiger-console`. `apps.json` and `tools/bundle.py` assemble `GameTiger-full.uf2` from their releases. The [Developer's Guide](docs/dev_guide.md) explains how to build and test it, and how its parts work.

### To do
* Add more games
* Sound for Game Boy games
* A setting for the sleep time

## History

| February 2022 | February 2022 | May 2023 | V3 with earlier firmware |
|---|---|---|---|
| ![First prototype](docs/images/8-feb-2022.jpeg) | ![Wooden case](docs/images/22-feb-2022.jpeg) | ![Prototype with a battery](docs/images/13-may-2023.jpeg) | ![V3 with earlier firmware](docs/images/gametiger-gameboy.jpeg) |

Videos of the earlier versions: [V2](https://youtu.be/e6qAUd7l6A4) and [V1](https://youtu.be/edIZAm9zVC8).

## License
The firmware is open source under the [MIT license](LICENSE). [Doom](https://github.com/GameTiger-console/doom) is under the GPL-2.0 instead; the other programs are MIT, like the firmware. Third-party components keep their own licenses, listed in [THIRD_PARTY.md](THIRD_PARTY.md) and in each program's repository.

## References
* [Hardware Design with RP2040](https://datasheets.raspberrypi.com/rp2040/hardware-design-with-rp2040.pdf)
* [Minimal RP2040 Board](http://www.technoblogy.com/show?3U75)
* [HAGL Graphics Library](https://github.com/tuupola/hagl)
* [PCB Design for RP2040 youtube video](https://www.youtube.com/watch?v=kcwvuwetgEQ)
