# Developer's Guide

This page contains details on setting up the development environment  for writing your own software for GameTiger console

## Building the firmware

First install required packages
```bash
sudo apt-get update
sudo apt-get install  git cmake build-essential gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
```

Clone the main repo
```bash
git clone https://github.com/codetiger/GameTiger
```

Clone version 2.0.0 of *pico-sdk*, the version the firmware is tested with. The GameTiger board definition is part of this repo, so the standard SDK works.

```bash
git clone -b 2.0.0 https://github.com/raspberrypi/pico-sdk
git -C pico-sdk submodule update --init lib/tinyusb
```

Set required environment variables (make sure to use proper paths depending upon your setup)

```bash
export PICO_SDK_PATH=$PWD/pico-sdk
```

Now let us compile the software for GameTiger console

```bash
cd GameTiger
cmake -B build
cmake --build build -j4
```

Once the compilation is successful, a firmware file called *GameTiger.uf2* is generated in the *build* folder.
Power on the console by holding the *boot* button and copy *GameTiger.uf2* to the device.

Prebuilt firmware is available on the [releases page](https://github.com/codetiger/GameTiger/releases).

## Regenerating sprites and levels

The headers with sprite and level data are generated from the source images and [Tiled](https://www.mapeditor.org) maps. After changing those, run:

```bash
pip install -r content/requirements.txt
python content/image_util/sprite.py             # all sheets, or name the ones you need
python content/leveldata/genlevels.py
```

*alphanumfont.h* has no generator script and is maintained by hand.
