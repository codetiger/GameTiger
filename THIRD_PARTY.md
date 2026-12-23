# Third-party components

The MIT license in [LICENSE](LICENSE) covers GameTiger's own code. These components keep their own terms.

| Component | Location | License |
|---|---|---|
| Peanut-GB (includes code from SameBoy) | `firmware/third_party/peanut-gb` | MIT, see the file header |
| Semtech SX126x driver | `firmware/src/drivers/lora/sx126x*` | Clear BSD, see `firmware/src/drivers/lora/License/LICENSE.txt` |
| Raspberry Pi Pico SDK import script and board header | `pico_sdk_import.cmake`, `firmware/boards` | BSD-3-Clause |

The following were also taken from elsewhere, and their license has not been recorded here yet:

- 2048 board move and combine code in `firmware/src/screens/g2048screen.cpp`, from https://github.com/yerzhan7/2048
- Ninja Frog art in `assets/sprites/ninjafrog` and `assets/levels`
- Matrix Rain Game Boy ROM in `firmware/src/screens/gbgames`
- Vendor symbols, footprints and 3D models in `hardware/pcb/parts`
