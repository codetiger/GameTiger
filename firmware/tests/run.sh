#!/bin/sh
# Builds and runs all tests on this computer. Needs a C++ compiler.
# Usage: run.sh [folder for screenshots of the games and recordings of the sounds]
set -e
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
FLAGS="-std=c++17 -O1 -g -Wall -fsanitize=address,undefined -fno-sanitize-recover=all"
ENGINE="src/engine/assets.cpp src/engine/effects.cpp src/engine/font.cpp src/engine/framebuffer.cpp src/engine/image.cpp src/engine/sound.cpp src/engine/text.cpp src/engine/theme.cpp"
SAVES="-DSAVE_AREA_SIZE=65536 -DGAME_SAVE_AREA_SIZE=1114112"
# What the firmware shares with the separate programs, see ../sdk
SDK="-I../sdk/src -I../sdk/assets -I../sdk/third_party"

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

${CXX:-c++} $FLAGS -DSAVE_AREA_SIZE=65536 -Isrc $SDK \
    tests/savedata_test.cpp src/engine/savedata.cpp -o "$BUILD/savedata_test" &
PIDS="$!"
${CXX:-c++} $FLAGS $SAVES -Itests/host -Isrc $SDK \
    tests/gamesave_test.cpp src/engine/gamesave.cpp -o "$BUILD/gamesave_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS -Itests/host -Isrc -Iassets $SDK \
    tests/games_test.cpp $ENGINE src/engine/game.cpp -o "$BUILD/games_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS $SAVES -Itests/host -Isrc -Iassets -Ithird_party $SDK \
    tests/screens_test.cpp $ENGINE src/engine/batterysave.cpp src/engine/gamesave.cpp src/screens/aboutscreen.cpp src/screens/gameboyscreen.cpp src/screens/menuscreen.cpp \
    -o "$BUILD/screens_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS -Isrc $SDK tests/nes_test.cpp src/nes/*.cpp -o "$BUILD/nes_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS -Itests/host -Isrc $SDK tests/sound_test.cpp src/engine/sound.cpp -o "$BUILD/sound_test" &
PIDS="$PIDS $!"
for file in ff ffunicode; do
    ${CC:-cc} -O1 -g -DFF_USE_MKFS=1 -c ../sdk/third_party/fatfs/$file.c -o "$BUILD/$file.o" &
    PIDS="$PIDS $!"
done
${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 -Itests/host -Isrc -Ithird_party $SDK -c tests/storage_test.cpp -o "$BUILD/storage_test.o" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 -DGAMETIGER_VERSION='"v1.2.3"' -Itests/host -Isrc -Iassets -Ithird_party $SDK \
    -c tests/usb_test.cpp -o "$BUILD/usb_test.o" &
PIDS="$PIDS $!"
# All in one file, so that it needs only one compiler run
${CXX:-c++} $FLAGS $SAVES -DROM_AREA_SIZE=5111808 -DFF_USE_MKFS=1 -Itests/host -Isrc -Iassets -Ithird_party $SDK \
    -c tests/romlist_test.cpp -o "$BUILD/romlist_test.o" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS $SAVES -DROM_AREA_SIZE=5111808 -DFF_USE_MKFS=1 -Itests/host -Isrc -Iassets -Ithird_party $SDK \
    -c tests/python_test.cpp -o "$BUILD/python_test.o" &
PIDS="$PIDS $!"
# Without the sanitizers, as it searches the whole stack for objects
mkdir "$BUILD/python"
for part in 0 1 2 3; do
    find "$PWD/third_party/micropython" "$PWD/src/python" -name "*.c" | awk "NR % 4 == $part" \
        | (cd "$BUILD/python" && xargs ${CC:-cc} -O1 -g -w -I"$OLDPWD/src/python" -I"$OLDPWD/third_party/micropython" -c) &
    PIDS="$PIDS $!"
done
for file in drivers/sdcard engine/storage; do
    ${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 -Isrc $SDK -c ../sdk/src/$file.cpp -o "$BUILD/$(basename $file).o" &
    PIDS="$PIDS $!"
done
wait_all $PIDS
${CXX:-c++} $FLAGS "$BUILD/romlist_test.o" "$BUILD/sdcard.o" "$BUILD/storage.o" "$BUILD/ff.o" "$BUILD/ffunicode.o" -o "$BUILD/romlist_test" &
PIDS="$!"
${CXX:-c++} $FLAGS "$BUILD/usb_test.o" "$BUILD/sdcard.o" "$BUILD/storage.o" "$BUILD/ff.o" "$BUILD/ffunicode.o" -o "$BUILD/usb_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS "$BUILD/storage_test.o" "$BUILD/sdcard.o" "$BUILD/storage.o" "$BUILD/ff.o" "$BUILD/ffunicode.o" -o "$BUILD/storage_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS "$BUILD/python_test.o" "$BUILD"/python/*.o "$BUILD/sdcard.o" "$BUILD/storage.o" "$BUILD/ff.o" "$BUILD/ffunicode.o" \
    -o "$BUILD/python_test" &
PIDS="$PIDS $!"
wait_all $PIDS

PIDS=""
start storage "$BUILD/storage_test"
start romlist "$BUILD/romlist_test"
start python "$BUILD/python_test" ../python
for level in 1 2 3; do
    start "players$level" "$BUILD/python_test" --players $level ../python
done
for stage in 1 2 3 4 5; do
    start "frog$stage" "$BUILD/python_test" --frog $stage ../python
done
for part in 0 1 2 3; do
    start "cardsave$part" "$BUILD/romlist_test" --power-cuts $part 4
done
start usb "$BUILD/usb_test"
start nes "$BUILD/nes_test"
start sound "$BUILD/sound_test"
start screens "$BUILD/screens_test"
start gamesave "$BUILD/gamesave_test"
start games "$BUILD/games_test"
for seed in 1 2 3 4; do
    start "savedata$seed" sh -c '"$1" "$2" > /dev/null' sh "$BUILD/savedata_test" $seed
done
wait_all $PIDS
echo "All tests passed"

if [ -n "$1" ]; then
    mkdir -p "$1"
    "$BUILD/games_test" "$1"
    "$BUILD/screens_test" "$1"
    "$BUILD/romlist_test" "$1"
    "$BUILD/python_test" ../python "$1"
    for level in 1 2 3; do
        "$BUILD/python_test" --players $level ../python "$1"
    done
    for stage in 1 2 3 4 5; do
        "$BUILD/python_test" --frog $stage ../python "$1"
    done
    "$BUILD/usb_test" "$1"
    "$BUILD/sound_test" "$1"
fi
