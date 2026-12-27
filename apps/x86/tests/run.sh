#!/bin/sh
# Builds and runs the tests of the PC emulator on this computer. Needs a C++ compiler.
# Usage: run.sh [tests.bin]    (from singlestep.py)
set -e
[ -z "$1" ] || STEPS=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
FLAGS="-std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -I../../firmware/third_party -I../../firmware/src -I../../firmware/assets"
PIDS=""
for name in ram cpu boot; do
    ${CXX:-c++} $FLAGS tests/${name}_test.cpp -o "$BUILD/$name" &
    PIDS="$PIDS $!"
done
${CXX:-c++} $FLAGS tests/input_test.cpp src/input.cpp -o "$BUILD/input" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS -Wno-missing-field-initializers -Itests/host tests/ui_test.cpp -o "$BUILD/ui" &
PIDS="$PIDS $!"
for pid in $PIDS; do wait $pid; done
"$BUILD/ram"
"$BUILD/input"
"$BUILD/ui"
"$BUILD/boot"
"$BUILD/cpu" $STEPS
echo "All tests of the PC passed"
