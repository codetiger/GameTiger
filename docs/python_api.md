# Writing a game in Python

Games in Python run from the microSD card. You need a computer with a text editor, but no compiler, and nothing has to be flashed.

1. Copy [`catch.py`](../python/catch.py) or [`snake.py`](../python/snake.py) to a folder called `python` on the card. Each game is one `.py` file, and its name is shown in the menu. *USB storage* in the settings shows the card as a drive on your computer.
2. In the menu, choose *Python*, and then the game. The list also has the games that are built into the console.
3. Change the file, eject the drive, and start the game again.

The built-in games are good examples to learn from: [`2048.py`](../python/2048.py), [`blocks.py`](../python/blocks.py), [`garden_snake.py`](../python/garden_snake.py), [`minesweeper.py`](../python/minesweeper.py), [`ninja_frog.py`](../python/ninja_frog.py) and [`tic_tac_toe.py`](../python/tic_tac_toe.py). They show how to move things smoothly, use effects, draw images with a few lines of code, and build stages with physics and pictures. Copy one of them to the card to change it: a file with the same name replaces the built-in game in the list, until you delete or rename it.

If a script has an error, the console shows its line and the reason.

**Without the console:** the simulator runs a game in a window on your computer, and starts it again whenever you save the file. It needs CMake, a C++ compiler and SDL2 (`brew install cmake sdl2` on a Mac, or `apt install cmake g++ libsdl2-dev`).

```
tools/simulator.sh python/catch.py
```

| Key | On the console |
|---|---|
| Arrows, or W A S D | Up, Left, Down, Right |
| X, or Space | A |
| Z, or C | B |
| Enter, or P | Start |
| Backspace, or Escape | Select, which closes the window |

`--level 2` starts the second level. `--picture file.bmp 5` saves what the screen shows after 5 seconds, without opening a window. Saved scores and progress are put next to the script.

`python tools/record.py mygame.py --from 2 --to 8` records a GIF of your game, to show it to others. It needs `pip install -r tools/requirements.txt`, and saves to `docs/images` unless you add `--output folder`. No keys are pressed, so it suits games that move by themselves.

It draws the same pictures, but a computer is much faster and gives the game more memory. So try your game on the console from time to time.

## A complete game

```python
from gametiger import *

class Dodge(Game):
    def on_start(self):
        self.x = 150
        self.rock_x = random_int(300)
        self.rock_y = 0
        self.set_tick_time(20)
        self.wait_for_start()

    def on_tick(self):
        if self.is_held(KEY_LEFT):
            self.x = max(self.x - 4, 0)
        if self.is_held(KEY_RIGHT):
            self.x = min(self.x + 4, WIDTH - 20)
        self.rock_y += 4
        if self.rock_y > 200 and abs(self.rock_x - self.x) < 20:
            self.game_over()
        elif self.rock_y > HEIGHT:
            self.score += 1
            self.rock_x = random_int(300)
            self.rock_y = 0

    def on_draw(self, screen):
        screen.clear(0x101830)
        screen.fill_rect(self.x, 220, 20, 20, 0xFFC800)
        screen.fill_rect(self.rock_x, self.rock_y, 20, 20, 0xA0A0A0)
        screen.text(self.score, 8, 8)

run(Dodge)
```

The last line tells the console which class is the game.

The system takes care of starting, pausing, trying again and leaving, of the high score, and of the texts and keys for all of this. Start pauses, and Select leaves the game. Select also stops a script that hangs: hold it until the list appears.

## Functions of your class

Only `on_start` and `on_draw` are required.

| Function | Called |
|---|---|
| `on_start(self)` | At the start of each round. Set everything up here |
| `on_draw(self, screen)` | On every frame. Draw the whole screen |
| `on_tick(self)` | At the rate set with `set_tick_time`. Best for moving things |
| `on_update(self, ms)` | On every frame, with the time since the last one |
| `on_key(self, key)` | When a key is pressed |
| `on_key_held(self, key)` | Again and again while a key is held |
| `on_key_released(self, key)` | When a key is released |

The keys are `KEY_UP`, `KEY_DOWN`, `KEY_LEFT`, `KEY_RIGHT`, `KEY_A` and `KEY_B`.

## What `self` offers

| | Purpose |
|---|---|
| `self.score` | The score, starting at 0 in each round. Change it as you like, for example with `self.score += 1` |
| `self.high_score` | The best score, which is saved on the card. Read only |
| `self.level` | The chosen [level](#levels), starting with 1. Read only |
| `self.set_tick_time(ms)` | Time between calls of `on_tick` |
| `self.tick_part` | How much of the time until the next `on_tick` has passed, from 0 to 1. See [Smooth movement](#smooth-movement) |
| `self.burst(x, y, color, count, speed, gravity)`, `self.shake(strength, ms)` | [Effects](#effects) |
| `self.save_data(data)`, `self.load_data(default)` | [Progress](#progress) that stays when the console is off |
| `self.wait_for_start()` | In `on_start`: shows "Press A to start" before the first round |
| `self.is_held(key)` | Whether a key is held right now |
| `self.set_key_repeat(delay_ms, interval_ms)` | When `on_key_held` is called |
| `self.game_over()` | Ends the round. Takes a text of up to 31 letters and a sound, if you like |
| `self.game_won()` | Ends the round with "You won", or your own text |
| `self.pause()`, `self.is_playing()` | Pauses the game, and tells whether it is neither paused nor over |
| `self.set_music(melody, bass)` | In `on_start`: plays music during the round, see [Sounds and music](#sounds-music-and-random-numbers). The bass is optional |

## Drawing

The screen has 320 x 240 pixels (`WIDTH` and `HEIGHT`), and x and y start at the top left. Colors are written as `0xRRGGBB`. Positions can have a fraction, and be outside of the screen.

| Function | Draws |
|---|---|
| `screen.clear(color)` | The whole screen in one color |
| `screen.fill_rect(x, y, width, height, color, alpha)` | A filled rectangle. With an alpha from 0 to 255, things behind it shine through |
| `screen.round_rect(x, y, width, height, radius, color)` | A filled rectangle with round corners |
| `screen.circle(x, y, radius, color)` | A filled circle around x and y |
| `screen.line(x1, y1, x2, y2, width, color)` | A line with smooth edges and round ends. Unlike the other shapes, it can start between two pixels |
| `screen.ring(x, y, radius, width, color, part)` | A circle that is not filled, with a line of this width. With a part from 0 to 1, only as much of it, clockwise from the top |
| `screen.rect(x, y, width, height, color)` | An outline |
| `screen.pixel(x, y, color)` | One pixel |
| `screen.text(text, x, y, scale, font=, color=)` | Text or a number. Only the text and its position are needed, see below |
| `screen.text_right(text, x, y, scale, font=, color=)` | The same, but ending at x |
| `screen.text_center(text, y, scale, font=, color=)` | The same, in the middle of the screen |
| `screen.image(image, x, y)` | An image |
| `screen.images(image, places, x, y, step)` | The same image at many places |
| `screen.tiles(images, cells, columns, x, y)` | A board made of images, or of the frames of a [sheet](#pictures) |
| `screen.sprite(sheet, frame, x, y, flip)` | A frame of a [sheet](#pictures). With `True` for flip, it is mirrored |
| `screen.background(sheet, frame, x, y)` | A frame that repeats over the whole screen |

**Text** can use one of these fonts, in any color:

| Font | Height of a line | Best for |
|---|---|---|
| `SMALL` | 18 pixels | Labels and hints |
| `NORMAL` | 24 pixels | Most texts |
| `LARGE` | 37 pixels | Titles and scores |
| `PIXEL` | 8 pixels | A retro look. Its hard edges stay sharp with a scale of 2 or more |

```python
screen.text("Level 4", 10, 10, font=LARGE, color=0xFFBE3C)
screen.text_center("Ready?", 100, 3, font=PIXEL)
```

These have punctuation and the accented letters of Western Europe. Without a font and a color, the text is white with a black outline, which is easy to read on any background. That font only has letters, digits, dots and dashes, and lines of 16 pixels.

`text_width(text, font, scale)` returns how wide a text is, for example to draw a frame around it.

**Images** are drawn with letters, and each letter stands for a color. Dots and spaces are transparent. Create images once, outside of the class, and not while the game runs:

```python
HEART = Image((
    ".rr.rr.",
    "rrrrrrr",
    "rrrrrrr",
    ".rrrrr.",
    "..rrr..",
    "...r...",
), {"r": 0xE03030})
```

**Many things at once:** each call takes time, so draw many things with a single one.

- `images` takes a list of places. With a step, the places count in cells: `screen.images(BLOCK, [(0, 0), (3, 1)], 10, 30, 8)` draws at 10, 30 and at 34, 38.
- `tiles` takes a list of images and a board with the number of the image for each cell, row by row. `None` as image leaves the cell empty. A `bytearray` for the board saves memory.

```python
board = bytearray(10 * 20)
board[3 + 5 * 10] = 1   # Column 3 in row 5
screen.tiles((None, RED_BLOCK, BLUE_BLOCK), board, 10, 80, 20)
```

## Pictures

Larger pictures and animations come from PNG files. They stay in the flash of the console, so they take no memory, and there can be a lot of them. This needs the repository and Python with Pillow on your computer (`pip install Pillow`).

1. Write a list next to your script, with the same name and the ending `.pictures`. Each line has a name of your choice, a PNG file, and the width and height of one frame. Files can have many frames in rows, like most animations and tiles that you find on the web:

   ```
   hero    pictures/hero_run.png   32 32
   tiles   pictures/terrain.png    16 16
   sky     pictures/sky.png
   ```

2. Run `python tools/pictures.py python/mygame.pictures`. The simulator then finds them.
3. For the console, add `--pack`. This creates `mygame.game`, a single file with the script and its pictures. Copy it to the folder `python` on the card, instead of the script.

In the script, a `Sheet` gives you the frames of one name. It has a `width`, a `height` and the number of `frames`:

```python
HERO = Sheet("hero")

def on_draw(self, screen):
    screen.background(SKY, 0)
    screen.sprite(HERO, self.time // 50, self.x, self.y, self.goes_left)
```

Frames count from 0, and the first one follows after the last one. So a number that grows with the time plays an animation. For `screen.tiles`, 1 is the first frame of a sheet, and 0 leaves the cell empty. A map can be larger than the screen: draw it at `-camera_x, -camera_y`, and only the visible part takes time.

A frame has up to 320 x 240 pixels, and a sheet up to 255 colors. Pixels are drawn or not, so soft edges become hard ones.

## Physics

A `World` is a map with walls, and a `Body` is something that moves in it:

```python
def on_start(self):
    self.world = World(CELLS, 40, 16)
    self.body = Body(20, 50, 18, 24)
    self.body.gravity = 900

def on_update(self, ms):
    body = self.body
    body.vx = 120 * (self.is_held(KEY_RIGHT) - self.is_held(KEY_LEFT))
    self.world.move(body, ms)

def on_key(self, key):
    if key == KEY_A and self.body.on_ground:
        self.body.vy = -300
```

| | Purpose |
|---|---|
| `World(cells, columns, size, platforms, passable)` | The cells are a `bytearray`, row by row, as for `screen.tiles`. 0 is empty, and all others are walls. The size of a cell is 16 pixels if left out. The last two are lists of numbers that are not walls: platforms only stop what falls onto them, and nothing stops at passable ones |
| `world.move(body, ms)` | Moves the body for this time, up to the next wall |
| `world.is_solid(x, y)` | Whether a wall or platform is at this place, for example to see if there is ground ahead |
| `Body(x, y, width, height)` | Its place and size in pixels |
| `body.x`, `body.y` | Where it is. Change them to put it somewhere else |
| `body.vx`, `body.vy` | Its speed in pixels per second |
| `body.gravity` | How much `vy` grows in each second. 0 if you do not set it |
| `body.drop` | Set it to `True` to fall through platforms |
| `body.on_ground`, `body.on_ceiling`, `body.on_wall` | What the last move ran into. `on_wall` is -1 for a wall on the left, 1 for the right, and otherwise 0 |
| `body.touches(other)` | Whether two bodies overlap |

The map ends with a wall on the left and right. It is open at the top and bottom, so check `body.y` to find out if something has fallen into a hole.

## Smooth movement

`on_tick` moves things in steps, and the screen is drawn more often than that. To hide the steps, remember the last place of a thing, and draw it between its two places:

```python
def on_tick(self):
    self.last_x = self.x
    self.x += 10

def on_draw(self, screen):
    screen.clear(0)
    screen.circle(lerp(self.last_x, self.x, self.tick_part), 100, 8, 0xFFC800)
```

- `lerp(a, b, part)` returns the number between a and b: a for the part 0, b for 1.
- `ease(part)` also goes from 0 to 1, but starts and stops gently. `lerp(a, b, ease(part))` looks good for menus and falling pieces.

## Effects

The console moves and draws these by itself, on top of your picture:

- `self.burst(x, y, 0xFFC800)` lets small particles fly in all directions. You can add how many there are (12), how fast they are (80 pixels per second), and how strongly they fall (160, or 0 to let them float). There are at most 64 at a time.
- `self.shake()` shakes the screen. You can add the strength (4 pixels) and the time (300 ms).

## Levels

With a line like this near the top of the file, the player can choose a level in the list:

```python
# Levels: Easy, Normal, Hard
```

`self.level` is then 1, 2 or 3. There can be up to 6 levels. Keep the names short, and the line within the first 500 letters of the file.

## Progress

`self.save_data` keeps numbers, texts, lists, tuples and dicts on the card, and `self.load_data` returns them. The first time, there is nothing yet, and it returns the default:

```python
def on_start(self):
    self.progress = self.load_data({"stage": 1, "coins": 0})

def stage_done(self):
    self.progress["stage"] += 1
    self.save_data(self.progress)
```

Save when something important happens, and not all the time: each time the card is written, the game stops for a moment. The console writes at most once per second, and always when the player leaves. Up to 2047 letters fit, counted as `repr(data)` shows them. The high score is saved without any of this.

## Sounds, music and random numbers

`play_sound(SOUND_PICKUP)` plays one of `SOUND_CLICK`, `SOUND_SELECT`, `SOUND_MOVE`, `SOUND_DROP`, `SOUND_PICKUP`, `SOUND_BONUS`, `SOUND_JUMP`, `SOUND_HIT`, `SOUND_EXPLOSION`, `SOUND_WIN` and `SOUND_LOSE`.

Music is written as text in the RTTTL format, once used for ringtones. The bass is optional, and should be as long as the melody:

```python
self.set_music("Name:d=8,o=5,b=140:c,e,g,4c6,p,4g", "Name:d=4,o=3,b=140:c,g,c,8g")
```

`d` is the usual note length, `o` the octave and `b` the beats per minute. `4c6` is a quarter note C in octave 6, `f#` is a sharp, `p` is a pause, and a dot makes a note half as long again.

`random_int(6)` returns 0 to 5.

## Limits

- **Memory:** a game has up to 48 KB for its variables, lists and images. Each pixel of an image takes 2 bytes. Pictures from [PNG files](#pictures) take none. If this is not enough, the game ends with a `MemoryError`.
- **Long scripts:** the console reads a script one function or class after the other, and a class with more than about 200 lines can be too much at once. Split it into two, where the second one builds on the first: `class Hero(Game):` and then `class MyGame(Hero):`.
- **Modules:** this is [MicroPython](https://micropython.org) with `math`, `array`, `collections` and `struct`, among others. A game cannot import other files, and cannot use the hardware directly.
- **Not quite the Python of a computer:** `0 in my_bytearray` and `my_bytearray[2:4] = ...` do not work, for example, and whole numbers only go up to about a billion. The [differences](https://docs.micropython.org/en/latest/genrst/index.html) are listed in the guide of MicroPython.
- **Deep recursion:** a function that calls itself more than about 20 levels deep ends with an error.
- `print` writes to the USB serial port, which helps to find errors. The complete text of an error appears there too.
