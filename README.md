<p align="center">
    <img src="docs/images/tiger.png" width="200">
</p>
<p align="center">
    <img src="docs/images/gametiger.png" width="300"></p>
</p>

## About GameTiger Console
A retro-themed gaming console, crafted and tailored exclusively for educational enjoyment. The console boasts a custom-designed printed circuit board (PCB), meticulously created entirely from the ground up, and is centered around the remarkable RP2040 MCU chip. The primary objective of this endeavor is to maintain complete openness, facilitating the exploration of electronic PCB design and the establishment of a platform that fosters the creation of games and emulators on microcontrollers.

<div style="display: flex; justify-content: space-between;">
    <img src="./docs/images/gametiger-gameboy.jpeg" alt="GameTiger Console" width="48%">
    <img src="./docs/images/pcb-back.jpeg" alt="GameTiger Console" width="48%">
</div>

## Games
|   |   |
|---|---|
| Snake | 2048 |
| ![Snake Game GameTiger Console](/docs/images/Snake.gif) | ![2048 Game GameTiger Console](/docs/images/2048.gif) 
| Tetris | Minesweeper |
| ![Tetris Game GameTiger Console](/docs/images/Tetris.gif) | ![Minesweeper Game GameTiger Console](/docs/images/Minesweeper.gif)
| Tic Tac Toe | Ninja Frog |
| ![Tic Tac Toe Game GameTiger Console](/docs/images/TicTacToe.gif) | ![Ninja Frog Game GameTiger Console](/docs/images/NinjaFrog.gif)

## Software
The software is constructed using the Pico C++ SDK, incorporating essential hardware interfacing functionalities. As an illustration, the well-known Snake game is already available. The following modules are currently available and are continually being developed.

* Operating System Drivers
    * Display driver
    * Button interrupts
    * Battery management system driver
* Framebuffer Library
    * Supports transparency
    * Streaming to display memory using DMA
    * Draw primitives (Line, Rect, Fill Rect)
    * Supports drawing images with alpha channel
* Sprite sheet 
    * Support for sprite sheet 
    * Basic tilemap support
* Font system based on Sprite sheet
* Menu system
    * Games

The software is well optimised to achieve a target of 30 frames per second. The Snake game achieves more than 44 FPS on a default settings without overclocking. 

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