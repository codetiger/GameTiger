#!/bin/sh
# Checks that the firmware leaves enough memory free.
# Usage: memory.sh GameTiger.elf
set -e

# The frame buffer (150 KB) and the home screen with its programs must fit into the heap.
# The programs on the card check their own heap, with sdk/tools/memory.sh.
MIN_HEAP=$((220 * 1024))
# High scores of old firmware are at 1.5 MB, and are taken over at the first start. The
# last 4 KB in front of them list the programs that the firmware brings, see tools/bundle.py.
MAX_FLASH=$((1536 * 1024 - 4096))

address() {
    value=$(arm-none-eabi-nm "$1" | awk -v name="$2" '$3 == name { print $1 }')
    [ -n "$value" ] || { echo "$2 not found in $1" >&2; exit 1; }
    echo $((0x$value))
}

STACK_LIMIT=$(address "$1" __StackLimit)
HEAP_START=$(address "$1" __end__)
FLASH_END=$(address "$1" __flash_binary_end)
FLASH_START=$(address "$1" __flash_binary_start)
HEAP=$((STACK_LIMIT - HEAP_START))
FLASH=$((FLASH_END - FLASH_START))

echo "Heap: $HEAP bytes, at least $MIN_HEAP needed"
echo "Flash: $FLASH bytes, at most $MAX_FLASH allowed"
[ "$HEAP" -ge "$MIN_HEAP" ] && [ "$FLASH" -le "$MAX_FLASH" ]
