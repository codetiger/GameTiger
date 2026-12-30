#!/bin/sh
# Builds and runs the tests of the firmware on this computer. Needs a C++ compiler. The
# engine has its own tests in ../sdk/tests, and each program on the card in its repository.
# Usage: run.sh [folder for screenshots]
set -e
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
FLAGS="-std=c++17 -O1 -g -Wall -fsanitize=address,undefined -fno-sanitize-recover=all"
SAVES="-DSAVE_AREA_SIZE=65536 -DGAME_SAVE_AREA_SIZE=1114112 -DROM_AREA_SIZE=5111808"
# The engine, which the firmware shares with the programs, see ../sdk
SDK="-I../sdk/tests/host -I../sdk/src -I../sdk/assets -I../sdk/third_party"
INCLUDES="-Isrc -Iassets $SDK"
ENGINE="../sdk/src/engine/assets.cpp ../sdk/src/engine/font.cpp ../sdk/src/engine/framebuffer.cpp ../sdk/src/engine/image.cpp ../sdk/src/engine/sound.cpp ../sdk/src/engine/text.cpp ../sdk/src/engine/theme.cpp"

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

${CXX:-c++} $FLAGS $SAVES $INCLUDES tests/screens_test.cpp $ENGINE src/screens/aboutscreen.cpp src/screens/menuassets.cpp src/screens/menuscreen.cpp \
    -o "$BUILD/screens_test" &
PIDS="$!"
for file in ff ffunicode; do
    ${CC:-cc} -O1 -g -DFF_USE_MKFS=1 -c ../sdk/third_party/fatfs/$file.c -o "$BUILD/$file.o" &
    PIDS="$PIDS $!"
done
for file in drivers/sdcard engine/storage; do
    ${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 $INCLUDES -c ../sdk/src/$file.cpp -o "$BUILD/$(basename $file).o" &
    PIDS="$PIDS $!"
done
${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 -DGAMETIGER_VERSION='"v1.2.3"' $INCLUDES -c tests/usb_test.cpp -o "$BUILD/usb_test.o" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS $SAVES -DFF_USE_MKFS=1 $INCLUDES -c tests/apps_test.cpp -o "$BUILD/apps_test.o" &
PIDS="$PIDS $!"
wait_all $PIDS
CARD="$BUILD/sdcard.o $BUILD/storage.o $BUILD/ff.o $BUILD/ffunicode.o"
${CXX:-c++} $FLAGS "$BUILD/apps_test.o" $CARD -o "$BUILD/apps_test" &
PIDS="$!"
${CXX:-c++} $FLAGS "$BUILD/usb_test.o" $CARD -o "$BUILD/usb_test" &
PIDS="$PIDS $!"
wait_all $PIDS

PIDS=""
start apps "$BUILD/apps_test"
start usb "$BUILD/usb_test"
start screens "$BUILD/screens_test"
wait_all $PIDS
echo "All tests passed"

if [ -n "$1" ]; then
    mkdir -p "$1"
    "$BUILD/screens_test" "$1"
    "$BUILD/apps_test" "$1"
    "$BUILD/usb_test" "$1"
fi
