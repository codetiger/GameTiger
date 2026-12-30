# Third-party components

The MIT license in [LICENSE](LICENSE) covers GameTiger's own code. These components keep their own terms. The circuit boards are in the repository [hardware](https://github.com/GameTiger-console/hardware), with their own list.

| Component | Location | License |
|---|---|---|
| Walnut-CGB (based on Peanut-GB, includes code from SameBoy), with the changes listed in its `README.md`. Not part of the firmware | `apps/gb-emu/third_party/walnut-cgb`, in the submodule from [GameTiger-console/gb-emu](https://github.com/GameTiger-console/gb-emu) | MIT, see `LICENSE` there |
| FatFs by ChaN, with the settings listed in its `README.md` | `sdk/third_party/fatfs`, in the submodule from [GameTiger-console/sdk](https://github.com/GameTiger-console/sdk) | BSD-1-Clause, see `LICENSE.txt` there |
| MicroPython 1.29.0 by Damien P. George and others, as described in its `README.md`. Not part of the firmware | `apps/micropython/third_party/micropython`, in the submodule from [GameTiger-console/micropython](https://github.com/GameTiger-console/micropython) | MIT, see `LICENSE` there |
| Nunito, a font by The Nunito Project Authors, also converted in `sdk/assets/generated/fonts.h` | `sdk/assets/fonts/nunito`, in the same submodule | SIL Open Font License 1.1, see `OFL.txt` there |
| Press Start 2P, a font by The Press Start 2P Project Authors, converted there as well | `sdk/assets/fonts/pressstart2p`, in the same submodule | SIL Open Font License 1.1, see `OFL.txt` there |
| rp2040-doom by Graham Sanderson, based on Chocolate Doom. Not part of the firmware: only a patch and the code for the console are here, and the rest is downloaded by `build.sh` | `apps/doom`, a submodule from [GameTiger-console/doom](https://github.com/GameTiger-console/doom) | GPL-2.0, see `COPYING.md` there. The game data is shareware of id Software. |
| tiny386 by Chunhui He and others, with parts of TinyEMU and QEMU, and the changes listed in its `README.md`. Not part of the firmware | `apps/x86/tiny386`, in the submodule from [GameTiger-console/x86](https://github.com/GameTiger-console/x86) | BSD-3-Clause, see `LICENSE` there. Some files are MIT, as noted in them |
| SeaBIOS by Kevin O'Connor and others, as built by tiny386. Not part of the firmware | `apps/x86/bios`, in the same submodule | LGPL-3.0, see `README.md` there |
| cgb-acid2 test ROM by Matt Currie, only used by the tests | `apps/gb-emu/tests/gbgames/colortest.h`, also by `tools/qemu/test.py` | MIT, https://github.com/mattcurrie/cgb-acid2 |
| Raspberry Pi Pico SDK 2.3.1. It is downloaded for building and part of the firmware. Only its import script is here, and a board header in the SDK | `pico_sdk_import.cmake`, `sdk/boards` | BSD-3-Clause, https://github.com/raspberrypi/pico-sdk |
| TinyUSB by Ha Thach and others, which comes with the Pico SDK and is part of the firmware | Not here | MIT, https://github.com/hathach/tinyusb |
| Ninja Frog art from *Pixel Adventure* and *Pixel Adventure 2* by Pixel Frog | `apps/micropython/assets/sprites/ninjafrog`, `assets/levels` and `games/ninja_frog.pic` there | CC0 1.0, see https://pixelfrog-assets.itch.io/pixel-adventure-1 and https://pixelfrog-assets.itch.io/pixel-adventure-2 |
| *Big Buck Bunny*, © 2008 Blender Foundation: a few seconds, converted to a GIF file | `docs/images/big-buck-bunny.gif` | CC BY 3.0, https://peach.blender.org |

The following were also taken from elsewhere, and their license has not been recorded here yet:

- Matrix Rain Game Boy ROM in `apps/gb-emu/tests/gbgames`, only used by its tests
- A few seconds of the *Bad Apple!!* shadow animation by Anira, with characters of *Touhou Project* by ZUN, in `docs/images/bad-apple.gif`
