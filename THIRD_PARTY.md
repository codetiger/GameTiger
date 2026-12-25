# Third-party components

The MIT license in [LICENSE](LICENSE) covers GameTiger's own code. These components keep their own terms.

| Component | Location | License |
|---|---|---|
| Walnut-CGB (based on Peanut-GB, includes code from SameBoy), with the changes listed in its `README.md` | `firmware/third_party/walnut-cgb` | MIT, see `LICENSE` there |
| FatFs by ChaN, with the settings listed in its `README.md` | `firmware/third_party/fatfs` | BSD-1-Clause, see `LICENSE.txt` there |
| MicroPython 1.29.0 by Damien P. George and others, as described in its `README.md` | `firmware/third_party/micropython` | MIT, see `LICENSE` there |
| cgb-acid2 test ROM by Matt Currie, only used by the tests | `firmware/tests/gbgames/colortest.h` | MIT, https://github.com/mattcurrie/cgb-acid2 |
| Raspberry Pi Pico SDK import script and board header | `pico_sdk_import.cmake`, `firmware/boards` | BSD-3-Clause |

The following were also taken from elsewhere, and their license has not been recorded here yet:

- 2048 board move and combine code in `firmware/src/screens/g2048screen.cpp`, from https://github.com/yerzhan7/2048
- Ninja Frog art in `assets/sprites/ninjafrog` and `assets/levels`
- Matrix Rain Game Boy ROM in `firmware/tests/gbgames`, only used by the tests
- Vendor symbols, footprints and 3D models in `hardware/pcb/parts`
