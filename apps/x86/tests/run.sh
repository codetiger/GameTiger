#!/bin/sh
# Builds and runs the tests of the PC emulator on this computer. Needs a compiler for C and C++.
# Usage: run.sh [folder for pc_test, to start images with it]
set -e
[ -z "$1" ] || { mkdir -p "$1"; KEEP=$(cd "$1" && pwd); }
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
CHECKS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
FOLDERS="-I. -Isrc -I../../firmware/third_party -I../../firmware/src -I../../firmware/assets"
FLAGS="-std=c++17 -Wall -Wextra $FOLDERS"
# As in CMakeLists.txt
PARTS="-DI386_ENABLE_FPU -DI386_ENABLE_MMX -DI386_ENABLE_SSE -DI386_ENABLE_SSE2"
# It counts on numbers that wrap around
WRAP="-w -fwrapv -fno-sanitize=shift"
PIDS=""
later() { "$@" & PIDS="$PIDS $!"; }
all() { for pid in $PIDS; do wait $pid; done; PIDS=""; }
later ${CXX:-c++} $FLAGS $CHECKS tests/ram_test.cpp -o "$BUILD/ram"
later ${CXX:-c++} $FLAGS $CHECKS tests/input_test.cpp src/input.cpp -o "$BUILD/input"
later ${CXX:-c++} $FLAGS $CHECKS -Wno-missing-field-initializers -Itests/host tests/ui_test.cpp -o "$BUILD/ui"
later ${CXX:-c++} $FLAGS $CHECKS -c tests/pc_test.cpp -o "$BUILD/pc_test.o"
for file in tiny386/*.c src/bios.S; do
    later ${CC:-cc} $CHECKS $WRAP $PARTS -I. -c "$file" -o "$BUILD/$(basename "$file").o"
done
all
${CXX:-c++} $CHECKS "$BUILD"/*.o -o "$BUILD/pc"
if [ -n "$KEEP" ]; then
    for file in tiny386/*.c src/bios.S; do later ${CC:-cc} -O2 $WRAP $PARTS -I. -c "$file" -o "$BUILD/$(basename "$file").o"; done
    later ${CXX:-c++} $FLAGS -O2 -c tests/pc_test.cpp -o "$BUILD/pc_test.o"
    all
    ${CXX:-c++} "$BUILD"/*.o -o "$KEEP/pc_test"
fi
# Linux checks the use of old stack frames by default, which takes many minutes for the processor
export ASAN_OPTIONS=detect_stack_use_after_return=0
for name in ram input ui pc; do later "$BUILD/$name"; done
all
echo "All tests of the PC passed"
