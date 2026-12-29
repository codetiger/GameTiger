# Third-party components

The MIT license in [LICENSE](LICENSE) covers GameTiger's own code. These components keep their own terms.

| Component | Location | License |
|---|---|---|
| Walnut-CGB (based on Peanut-GB, includes code from SameBoy), with the changes listed in its `README.md` | `firmware/third_party/walnut-cgb` | MIT, see `LICENSE` there |
| FatFs by ChaN, with the settings listed in its `README.md` | `firmware/third_party/fatfs` | BSD-1-Clause, see `LICENSE.txt` there |
| MicroPython 1.29.0 by Damien P. George and others, as described in its `README.md` | `firmware/third_party/micropython` | MIT, see `LICENSE` there |
| Nunito, a font by The Nunito Project Authors, also converted in `firmware/assets/generated/fonts.h` | `assets/fonts/nunito` | SIL Open Font License 1.1, see `OFL.txt` there |
| Press Start 2P, a font by The Press Start 2P Project Authors, converted there as well | `assets/fonts/pressstart2p` | SIL Open Font License 1.1, see `OFL.txt` there |
| rp2040-doom by Graham Sanderson, based on Chocolate Doom. Not part of the firmware: only a patch and the code for the console are here, and the rest is downloaded by `build.sh` | `apps/doom` | GPL-2.0, see `COPYING.md` there. The game data is shareware of id Software. |
| tiny386 by Chunhui He and others, with parts of TinyEMU and QEMU, and the changes listed in its `README.md`. Not part of the firmware | `apps/x86/tiny386` | BSD-3-Clause, see `LICENSE` there. Some files are MIT, as noted in them |
| SeaBIOS by Kevin O'Connor and others, as built by tiny386. Not part of the firmware | `apps/x86/bios` | LGPL-3.0, see `README.md` there |
| cgb-acid2 test ROM by Matt Currie, only used by the tests | `firmware/tests/gbgames/colortest.h` | MIT, https://github.com/mattcurrie/cgb-acid2 |
| Raspberry Pi Pico SDK 2.3.1. It is downloaded for building and part of the firmware. Only its import script and a board header are here | `pico_sdk_import.cmake`, `firmware/boards` | BSD-3-Clause, https://github.com/raspberrypi/pico-sdk |
| TinyUSB by Ha Thach and others, which comes with the Pico SDK and is part of the firmware | Not here | MIT, https://github.com/hathach/tinyusb |
| Ninja Frog art from *Pixel Adventure* and *Pixel Adventure 2* by Pixel Frog | `assets/sprites/ninjafrog`, `assets/levels`, `python/ninja_frog.pic` | CC0 1.0, see https://pixelfrog-assets.itch.io/pixel-adventure-1 and https://pixelfrog-assets.itch.io/pixel-adventure-2 |
| Copper areas around the core regulator of the RP2350, from the *Minimal* KiCad design by Raspberry Pi Ltd | `hardware/pcb/gametiger-v4/GameTigerV4.kicad_pcb` | MIT, Copyright 2026 Raspberry Pi Ltd, https://datasheets.raspberrypi.com/rp2350/ |
| *Big Buck Bunny*, © 2008 Blender Foundation: a few seconds, converted to a GIF file | `docs/images/big-buck-bunny.gif` | CC BY 3.0, https://peach.blender.org |

The following were also taken from elsewhere, and their license has not been recorded here yet:

- Matrix Rain Game Boy ROM in `firmware/tests/gbgames`, only used by the tests
- A few seconds of the *Bad Apple!!* shadow animation by Anira, with characters of *Touhou Project* by ZUN, in `docs/images/bad-apple.gif`
- Vendor symbols, footprints and 3D models in `hardware/pcb/parts`, and the symbol and footprint of the Molex 503398-1892 card holder, also in `hardware/pcb/gametiger-v4`
- 3D model of the JUSHUO AFC07-S15ECC-00 LCD connector (LCSC C262240), downloaded from EasyEDA, in `hardware/pcb/gametiger-v4/3dmodels/FPC_JUSHUO_AFC07-S15ECC-00.step`
