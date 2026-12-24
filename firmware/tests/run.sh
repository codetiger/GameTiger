#!/bin/sh
# Builds and runs all tests on this computer. Needs a C++ compiler.
# Usage: run.sh [folder for screenshots of the games and recordings of the sounds]
set -e
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
FLAGS="-std=c++17 -O1 -g -Wall -fsanitize=address,undefined -fno-sanitize-recover=all"

${CXX:-c++} $FLAGS -DSAVE_AREA_SIZE=65536 -Isrc \
    tests/savedata_test.cpp src/engine/savedata.cpp -o "$BUILD/savedata_test" &
${CXX:-c++} $FLAGS -Itests/host -Isrc -Iassets \
    tests/games_test.cpp src/engine/assets.cpp src/engine/game.cpp src/engine/image.cpp src/engine/level.cpp \
    src/engine/sound.cpp src/engine/text.cpp src/engine/tilemap.cpp src/screens/g2048screen.cpp src/screens/minescreen.cpp \
    src/screens/pa2screen.cpp src/screens/snakescreen.cpp src/screens/tetrisscreen.cpp src/screens/ticscreen.cpp \
    -o "$BUILD/games_test"
${CXX:-c++} $FLAGS -Itests/host -Isrc tests/sound_test.cpp src/engine/sound.cpp -o "$BUILD/sound_test"
wait $!

"$BUILD/sound_test"
"$BUILD/savedata_test" > "$BUILD/savedata.log" || { tail -20 "$BUILD/savedata.log"; exit 1; } &
"$BUILD/games_test"
wait $!
echo "Save storage passed"
if [ -n "$1" ]; then
    mkdir -p "$1"
    "$BUILD/games_test" "$1"
    "$BUILD/sound_test" "$1"
fi
