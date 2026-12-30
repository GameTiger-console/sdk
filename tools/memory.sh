#!/bin/sh
# Checks that a program leaves enough memory free.
# Usage: memory.sh program.elf minimum-heap-in-KB [maximum-flash-in-KB]
set -e
MIN_HEAP=$(($2 * 1024))
# The slot for programs, without its last block
MAX_FLASH=$((${3:-4800} * 1024))

address() {
    value=$(arm-none-eabi-nm "$1" | awk -v name="$2" '$3 == name { print $1 }')
    [ -n "$value" ] || { echo "$2 not found in $1" >&2; exit 1; }
    echo $((0x$value))
}

HEAP=$(($(address "$1" __StackLimit) - $(address "$1" __end__)))
FLASH=$(($(address "$1" __flash_binary_end) - $(address "$1" __flash_binary_start)))
echo "Heap: $HEAP bytes, at least $MIN_HEAP needed"
echo "Flash: $FLASH bytes, at most $MAX_FLASH allowed"
[ "$HEAP" -ge "$MIN_HEAP" ] && [ "$FLASH" -le "$MAX_FLASH" ]
