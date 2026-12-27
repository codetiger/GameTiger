#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BUILD=${1:-"$HERE/build"}
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to the Pico SDK directory}"
cmake -S "$HERE" -B "$BUILD" -DPICO_SDK_PATH="$PICO_SDK_PATH" -DPICO_NO_PICOTOOL=1 -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build "$BUILD" -j4
python3 "$HERE/pack.py" "$BUILD/gametiger_x86.bin" "$BUILD/x86.tiger"
