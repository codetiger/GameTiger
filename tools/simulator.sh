#!/bin/sh
# Runs a game in Python in a window on this computer, see docs/python_api.md.
# Needs cmake, a C++ compiler and SDL2 (brew install sdl2, or apt install libsdl2-dev).
# Usage: simulator.sh game.py [--level number] [--picture file.bmp seconds]
#        simulator.sh --build    (only builds it)
set -e
FIRMWARE="$(cd "$(dirname "$0")/../firmware" && pwd)"
BUILD="$FIRMWARE/simulator/build"
[ -f "$BUILD/CMakeCache.txt" ] || cmake -S "$FIRMWARE/simulator" -B "$BUILD" > /dev/null
cmake --build "$BUILD" --parallel 4 > "$BUILD/log.txt" 2>&1 || { cat "$BUILD/log.txt"; exit 1; }
[ "$1" = "--build" ] || exec "$BUILD/simulator" "$@"
