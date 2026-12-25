# Doom for GameTiger

This is [rp2040-doom](https://github.com/kilograham/rp2040-doom) by Graham Sanderson, changed for the display, the sound and the keys of GameTiger. It is a program of its own: the firmware copies it from the microSD card to the flash and starts it.

## Playing

Copy `doom.tiger` to the folder `apps` on the microSD card, and choose *Doom* in the menu. The first start takes a while, as the console copies the file. It stays in the flash until you play a Game Boy, NES or other game from the card.

| Key | In the game | In menus |
|---|---|---|
| Arrows | Walk and turn | Move |
| A | Shoot | Choose, yes |
| B | Open doors and use switches | Back, no |
| B + arrows | Run and step aside | |
| Select | Next weapon | |
| Select + Left / Right | Previous or next weapon | |
| Select + B | Map | |
| Start | Menu | Close the menu |
| Hold Select | Back to the GameTiger menu | |

Saved games stay in the flash of the console, in a part that nothing else uses. They get their name from the level and your health.

## Building

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
apps/doom/build.sh
```

The result is `apps/doom/build/doom.tiger`. The script downloads the versions of rp2040-doom and pico-extras that belong to this port, and applies `rp2040-doom.patch`. The code for the console is in the folder `gametiger`:

- `gt_lcd.c` sends the picture. Doom has 200 lines, so every fifth one is shown twice.
- `gt_audio.c` plays the sound with the PWM, in the same way as the firmware.
- `gt_input.c` translates the keys, sets the clock and returns to the firmware.

To change more of rp2040-doom, edit `build/rp2040-doom`, and write the result of `git diff` there to `rp2040-doom.patch`. Building again starts from the patch.

How the firmware starts such a program is described in the [Developer Guide](../../docs/dev_guide.md#separate-programs).

## License

Everything in this folder is under the GNU General Public License, version 2, see [COPYING.md](COPYING.md). It is not part of the firmware, which has another license. Who passes on `doom.tiger` also has to offer the source code: this folder and the versions that `build.sh` downloads.

`doom.tiger` contains the levels, pictures and sounds of the shareware version of Doom, © 1993 id Software, in the form that comes with rp2040-doom. They are not under the GPL, but under the terms of that shareware version.
