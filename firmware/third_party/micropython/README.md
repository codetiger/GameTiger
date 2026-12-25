# MicroPython

[MicroPython](https://github.com/micropython/micropython) 1.29.0, as created by its `embed` port. The only changes are the lines marked `GameTiger`, which allow its global state to be in memory from the heap. `tools/micropython.sh` makes them.

`genhdr` contains the names that the module `gametiger` uses. After adding one to `firmware/src/python`, or changing the settings in `mpconfigport.h` there, run `tools/micropython.sh` to create all of this again.
