# Writing a game

A game is a class derived from `Game`, in [`engine/game.h`](../firmware/src/engine/game.h). The system takes care of everything that is the same in each game, so a game only contains its own rules and drawing.

| The system does this | The game does this |
|---|---|
| Start, pause, try again and quit, with the texts and keys | Sets up a new round in `onStart` |
| Calls the game at a steady rate | Moves things in `onTick` |
| Reads the keys and repeats held ones | Reacts to them in `onKey` |
| Shows and saves the high score | Calls `addScore` |
| Shows the end of the game | Calls `gameOver` or `gameWon` |
| Plays sounds, and pauses the music with the game | Calls `playSound` and `setMusic` |

[`examplegame.h`](../firmware/tests/examplegame.h) is a small but complete game to copy from. The [Developer's Guide](dev_guide.md#adding-a-game) explains how to add a game to the menu.

## Functions to override

Only `onStart` and `onDraw` are required. While the game is paused or over, only `onDraw` and `onKeyReleased` are called.

| Function | Called |
|---|---|
| `onStart()` | At the start of each round. Reset everything here, not in a constructor |
| `onDraw(display)` | On every frame. Draw the whole screen |
| `onTick()` | At the rate set with `setTickTime`. Best for moving things, as the speed does not depend on the frame rate |
| `onUpdate(deltaTimeMS)` | On every frame, about 60 times a second. For smooth movement |
| `onKey(key)` | When a key is pressed |
| `onKeyHeld(key)` | Again and again while a key is held |
| `onKeyReleased(key)` | When a key is released |

## Functions to call

| Function | Purpose |
|---|---|
| `setTickTime(ms)` | Time between `onTick` calls. Can be changed at any time, for example to speed up |
| `waitForStart()` | In `onStart`: shows "Press A to start" before the first round |
| `pause()` | Pauses the game. Start always does this |
| `gameOver("Text", sound)` | Ends the round. Both can be left out |
| `gameWon()` | Ends the round with "You won" and a cheerful sound |
| `playSound(SOUND_PICKUP)` | Plays a sound effect, see [Sound](#sound) |
| `setMusic(melody, bass)` | In `onStart`: plays music during the round |
| `addScore(points)`, `setScore(score)` | Change the score, which starts at 0 in each round |
| `score()`, `highScore()` | Read the scores |
| `isHeld(key)` | Whether a key is held right now |
| `setKeyRepeat(delayMS, intervalMS)` | When `onKeyHeld` is called. Every 24 ms if left out |
| `isPlaying()` | Whether the game is neither paused nor over |

`option` holds the option chosen in the menu, such as the difficulty, starting at 1.

## Keys

| Key | During the game | Paused or over |
|---|---|---|
| Arrows, A, B | Go to the game | Up and Down choose in the menu, and A confirms. B continues, or leaves a game that is over |
| Start | Pauses | Continues or tries again |
| Select | Quits | Quits |

Keys are named `KEY_UP`, `KEY_DOWN`, `KEY_LEFT`, `KEY_RIGHT`, `KEY_A` and `KEY_B`.

## Helpers

All of these come with `engine/game.h`.

- **Board:** `Grid<uint8_t, 10, 20> board;` holds a board of 10 x 20 cells. Use `get(x, y)`, `set(x, y, value)`, `fill(value)` and `count(value)`. Positions outside of the board are safe: `get` returns 0, or the value given as third parameter, and `set` does nothing.
- **Text:** `drawTextCentered(display, "Hello", y)` or `drawText(display, "Hello", x, y, Align::RIGHT)`. Both take a scale and transparency at the end. The font has letters, digits, dots and dashes.
- **Random numbers:** `randomInt(6)` returns 0 to 5, and `shuffle(array)` mixes an array.
- **Drawing:** `display->clear(color)`, `fillRect`, `rect`, `hLine`, `vLine` and `setPixel`. The screen has 320 x 240 pixels, and anything outside of it is cut off. Colors are written as `Color(255, 200, 0)`.
- **Sprites:** `allGameSprite.drawSprite(display, index, Vec2(x, y))`. Include the sheet from `generated/` for the indexes.

## Sound

`playSound` returns at once, and the sound plays in the background. These effects are ready to use:

`SOUND_CLICK`, `SOUND_SELECT`, `SOUND_MOVE`, `SOUND_DROP`, `SOUND_PICKUP`, `SOUND_BONUS`, `SOUND_JUMP`, `SOUND_HIT`, `SOUND_EXPLOSION`, `SOUND_WIN`, `SOUND_LOSE`

A new effect is a list of tones. Each has a wave (`SQUARE`, `TRIANGLE` or `NOISE`), the pitch at its start and end in Hz, its length in ms, and the volume at its start and end from 0 to 100:

```cpp
static const Tone laserTones[] = {{SQUARE, 1800, 300, 150, 30, 0}};
static const SoundEffect LASER(laserTones);

playSound(LASER);
```

Music is written as text in the RTTTL format, once used for ringtones. The bass is optional, and should be as long as the melody:

```cpp
this->setMusic("Name:d=8,o=5,b=140:c,e,g,4c6,p,4g", "Name:d=4,o=3,b=140:c,g,c,8g");
```

`d` is the usual note length, `o` the octave and `b` the beats per minute. `4c6` is a quarter note C in octave 6, `f#` is a sharp, `p` is a pause, and a dot makes a note half as long again.

Players set the volume and turn music off in the settings. Given a folder, the [tests](#testing-on-a-computer) save all effects as WAV files.

## Things to avoid

- **Deep recursion and large local arrays.** The stack has only 2 KB. Keep boards and lists as members of the class.
- **Counting frames.** Use `onTick` or `deltaTimeMS` instead.
- **Your own pause, restart or score code.** The system already does this.

## Testing on a computer

`firmware/tests/run.sh` builds the games for the computer. It checks the rules and plays every game with random keys, which finds crashes, hangs and access outside of arrays. Given a folder, it also saves screenshots and sounds there:

```bash
firmware/tests/run.sh screenshots
```

To include a new game, add its source file to `run.sh`, and a `playRandomly` and `saveScreenshots` line to `main` in `firmware/tests/games_test.cpp`. The tests also run on GitHub for each change.
