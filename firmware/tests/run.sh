#!/bin/sh
# Builds and runs all tests on this computer. Needs a C++ compiler.
# Usage: run.sh [folder for screenshots of the games and recordings of the sounds]
set -e
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
FLAGS="-std=c++17 -O1 -g -Wall -fsanitize=address,undefined -fno-sanitize-recover=all"
ENGINE="src/engine/assets.cpp src/engine/framebuffer.cpp src/engine/image.cpp src/engine/sound.cpp src/engine/text.cpp src/engine/tilemap.cpp"
SAVES="-DSAVE_AREA_SIZE=65536 -DGAME_SAVE_AREA_SIZE=1114112"

# Waits for the given processes, and fails if any of them did
wait_all() {
    result=0
    for pid in "$@"; do
        wait "$pid" || result=1
    done
    return $result
}

# Runs a test in the background, and shows its output once it is done
start() {
    log="$BUILD/$1.log"
    shift
    { if "$@" > "$log" 2>&1; then cat "$log"; else tail -20 "$log"; exit 1; fi; } &
    PIDS="$PIDS $!"
}

${CXX:-c++} $FLAGS -DSAVE_AREA_SIZE=65536 -Isrc \
    tests/savedata_test.cpp src/engine/savedata.cpp -o "$BUILD/savedata_test" &
PIDS="$!"
${CXX:-c++} $FLAGS $SAVES -Itests/host -Isrc \
    tests/gamesave_test.cpp src/engine/gamesave.cpp -o "$BUILD/gamesave_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS -Itests/host -Isrc -Iassets \
    tests/games_test.cpp $ENGINE src/engine/game.cpp src/engine/level.cpp src/screens/g2048screen.cpp \
    src/screens/minescreen.cpp src/screens/pa2screen.cpp src/screens/snakescreen.cpp src/screens/tetrisscreen.cpp \
    src/screens/ticscreen.cpp -o "$BUILD/games_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS $SAVES -Itests/host -Isrc -Iassets -Ithird_party \
    tests/screens_test.cpp $ENGINE src/engine/gamesave.cpp src/screens/aboutscreen.cpp src/screens/gameboyscreen.cpp src/screens/menuscreen.cpp \
    -o "$BUILD/screens_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS -Itests/host -Isrc tests/sound_test.cpp src/engine/sound.cpp -o "$BUILD/sound_test" &
PIDS="$PIDS $!"
for file in ff ffunicode; do
    ${CC:-cc} -O1 -g -DFF_USE_MKFS=1 -c third_party/fatfs/$file.c -o "$BUILD/$file.o" &
    PIDS="$PIDS $!"
done
${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 -Isrc -Ithird_party -c tests/storage_test.cpp -o "$BUILD/storage_test.o" &
PIDS="$PIDS $!"
for file in drivers/sdcard engine/storage; do
    ${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 -Isrc -Ithird_party -c src/$file.cpp -o "$BUILD/$(basename $file).o" &
    PIDS="$PIDS $!"
done
wait_all $PIDS
${CXX:-c++} $FLAGS "$BUILD/storage_test.o" "$BUILD/sdcard.o" "$BUILD/storage.o" "$BUILD/ff.o" "$BUILD/ffunicode.o" -o "$BUILD/storage_test"

PIDS=""
start storage "$BUILD/storage_test"
start sound "$BUILD/sound_test"
start screens "$BUILD/screens_test"
start gamesave "$BUILD/gamesave_test"
for part in 0 1 2; do
    start "games$part" "$BUILD/games_test" --part $part 3
done
for seed in 1 2 3 4; do
    start "savedata$seed" sh -c '"$1" "$2" > /dev/null' sh "$BUILD/savedata_test" $seed
done
wait_all $PIDS
echo "All tests passed"

if [ -n "$1" ]; then
    mkdir -p "$1"
    "$BUILD/games_test" "$1"
    "$BUILD/screens_test" "$1"
    "$BUILD/sound_test" "$1"
fi
