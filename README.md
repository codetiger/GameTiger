<p align="center">
    <img src="docs/images/tiger.png" alt="Tiger" width="200">
</p>
<p align="center">
    <img src="docs/images/gametiger.png" alt="GameTiger" width="300"></p>
</p>

## About GameTiger Console
A retro-themed gaming console, crafted and tailored exclusively for educational enjoyment. The console boasts a custom-designed printed circuit board (PCB), meticulously created entirely from the ground up, and is centered around the remarkable RP2040 MCU chip. The primary objective of this endeavor is to maintain complete openness, facilitating the exploration of electronic PCB design and the establishment of a platform that fosters the creation of games and emulators on microcontrollers.

<div style="display: flex; justify-content: space-between;">
    <img src="./docs/images/gametiger-gameboy.jpeg" alt="GameTiger Console" width="48%">
    <img src="./docs/images/pcb-back.jpeg" alt="GameTiger Console" width="48%">
</div>

## Menus
<p align="center">
    <img src="docs/images/menu.gif" alt="Start screen and menus of the GameTiger Console" width="320">
</p>

## Games
All of them are written in Python, and you can change them or add your own from the microSD card. The console also plays Game Boy, Game Boy Color and NES games from the card, and [Doom](apps/doom/README.md).

|   |   |
|---|---|
| Blocks | Garden Snake |
| ![Blocks](/docs/images/blocks.gif) | ![Garden Snake](/docs/images/garden-snake.gif) |
| 2048 | Minesweeper |
| ![2048](/docs/images/2048.gif) | ![Minesweeper](/docs/images/minesweeper.gif) |
| Ninja Frog | Tic Tac Toe |
| ![Ninja Frog](/docs/images/ninja-frog.gif) | ![Tic Tac Toe](/docs/images/tic-tac-toe.gif) |

## Software
The firmware is constructed using the Pico C++ SDK, incorporating essential hardware interfacing functionalities. The games are Python scripts, which it runs with MicroPython. The following modules are currently available and are continually being developed.

* Operating System Drivers
    * Display driver
    * Buttons, which are read once per frame
    * Sound, with music and effects
    * microSD card, also as a USB drive for a computer
    * Battery management system driver
* Framebuffer Library
    * Supports transparency
    * Streaming to display memory using DMA
    * Draw primitives (Line, Rect, Fill Rect)
    * Supports drawing images with alpha channel
* Sprite sheet 
    * Support for sprite sheet 
* Fonts with smooth edges
* Python games, with sound, effects, physics, pictures, saved progress and a simulator for computers
* Emulators for Game Boy, Game Boy Color and NES games
* Separate programs from the microSD card, such as Doom
* Menu system
    * Home screen, lists of games and settings

The software is well optimised to achieve a target of 60 frames per second. 

Hardware V3:

[![GameTiger Console](https://img.youtube.com/vi/j1MeKHOfR0Q/0.jpg)](https://youtu.be/j1MeKHOfR0Q)

Hardware V2:

[![GameTiger Console](https://img.youtube.com/vi/e6qAUd7l6A4/0.jpg)](https://youtu.be/e6qAUd7l6A4)

Hardware V1:

[![GameTiger Console](https://img.youtube.com/vi/edIZAm9zVC8/0.jpg)](https://youtu.be/edIZAm9zVC8)


## Build your favourite games
If you're looking to contribute to the project by developing your own games for the GameTiger console, please refer to our developer guide for detailed instructions.
[Developer's Guide](docs/dev_guide.md)

The easiest way to start is a game in Python, which runs from the microSD card: [Writing a game in Python](docs/python_api.md)

## To Do
* Add more games
* Settings screen for display brightness and sleep time

## License
The project is open-sourced software licensed under the [MIT license](LICENSE). Third-party components keep their own licenses, listed in [THIRD_PARTY.md](THIRD_PARTY.md).

## References
* [Hardware Design with RP2040](https://datasheets.raspberrypi.com/rp2040/hardware-design-with-rp2040.pdf)
* [Minimal RP2040 Board](http://www.technoblogy.com/show?3U75)
* [HAGL Graphics Library](https://github.com/tuupola/hagl)
* [PCB Design for RP2040 youtube video](https://www.youtube.com/watch?v=kcwvuwetgEQ)