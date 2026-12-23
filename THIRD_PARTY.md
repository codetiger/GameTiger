# Third-party components

The MIT license in [LICENSE](LICENSE) covers GameTiger's own code. These components keep their own terms.

| Component | Location | License |
|---|---|---|
| Peanut-GB (includes code from SameBoy) | `core/Peanut-GB` | MIT, see the file header |
| Semtech SX126x driver | `core/LoRa/sx126x*` | Clear BSD, see `core/LoRa/License/LICENSE.txt` |
| Raspberry Pi Pico SDK import script and board header | `pico_sdk_import.cmake`, `boards` | BSD-3-Clause |

The following were also taken from elsewhere, and their license has not been recorded here yet:

- 2048 board move and combine code in `screens/g2048screen.cpp`, from https://github.com/yerzhan7/2048
- Ninja Frog art in `content/image_util/ninjafrog` and `content/leveldata`
- Matrix Rain Game Boy ROM in `screens/gbgames`
- Vendor symbols, footprints and 3D models in `PCB`
