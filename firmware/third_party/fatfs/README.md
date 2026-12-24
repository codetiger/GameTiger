# FatFs

[FatFs](https://elm-chan.org/fsw/ff/) R0.16 by ChaN, with the official patches 1 and 2. Patch 2 fixes security problems with damaged or manipulated cards (CVE-2026-6682, -6683 and -6687).

Only `ffconf.h` is changed, in the lines marked `GameTiger`. The functions it needs to access the card are in `src/engine/storage.cpp`.
