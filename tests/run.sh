#!/bin/sh
# Builds and runs the tests of the SDK on this computer. Needs a C++ compiler.
# Usage: run.sh [folder for screenshots and recordings of the sounds]
set -e
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT
FLAGS="-std=c++17 -O1 -g -Wall -fsanitize=address,undefined -fno-sanitize-recover=all"
SAVES="-DSAVE_AREA_SIZE=65536 -DGAME_SAVE_AREA_SIZE=1114112 -DROM_AREA_SIZE=5111808"
INCLUDES="-Itests/host -Isrc -Iassets -Ithird_party"
ENGINE="src/engine/assets.cpp src/engine/font.cpp src/engine/framebuffer.cpp src/engine/image.cpp src/engine/text.cpp src/engine/theme.cpp"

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

${CXX:-c++} $FLAGS -DSAVE_AREA_SIZE=65536 -Isrc tests/savedata_test.cpp src/engine/savedata.cpp -o "$BUILD/savedata_test" &
PIDS="$!"
${CXX:-c++} $FLAGS $SAVES $INCLUDES tests/gamesave_test.cpp src/engine/gamesave.cpp -o "$BUILD/gamesave_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS $INCLUDES tests/engine_test.cpp $ENGINE -o "$BUILD/engine_test" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS $INCLUDES tests/sound_test.cpp src/engine/sound.cpp -o "$BUILD/sound_test" &
PIDS="$PIDS $!"
for file in ff ffunicode; do
    ${CC:-cc} -O1 -g -DFF_USE_MKFS=1 -c third_party/fatfs/$file.c -o "$BUILD/$file.o" &
    PIDS="$PIDS $!"
done
for file in drivers/sdcard engine/storage; do
    ${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 $INCLUDES -c src/$file.cpp -o "$BUILD/$(basename $file).o" &
    PIDS="$PIDS $!"
done
${CXX:-c++} $FLAGS -DFF_USE_MKFS=1 $INCLUDES -c tests/storage_test.cpp -o "$BUILD/storage_test.o" &
PIDS="$PIDS $!"
${CXX:-c++} $FLAGS $SAVES -DFF_USE_MKFS=1 $INCLUDES -c tests/list_test.cpp -o "$BUILD/list_test.o" &
PIDS="$PIDS $!"
wait_all $PIDS
CARD="$BUILD/sdcard.o $BUILD/storage.o $BUILD/ff.o $BUILD/ffunicode.o"
${CXX:-c++} $FLAGS "$BUILD/storage_test.o" $CARD -o "$BUILD/storage_test" &
PIDS="$!"
${CXX:-c++} $FLAGS "$BUILD/list_test.o" $CARD -o "$BUILD/list_test" &
PIDS="$PIDS $!"
wait_all $PIDS

PIDS=""
start storage "$BUILD/storage_test"
start list "$BUILD/list_test"
for part in 0 1 2 3; do
    start "cardsave$part" "$BUILD/list_test" --power-cuts $part 4
done
start sound "$BUILD/sound_test"
start engine "$BUILD/engine_test"
start gamesave "$BUILD/gamesave_test"
for seed in 1 2 3 4; do
    start "savedata$seed" sh -c '"$1" "$2" > /dev/null' sh "$BUILD/savedata_test" $seed
done
wait_all $PIDS
echo "All tests of the SDK passed"

if [ -n "$1" ]; then
    mkdir -p "$1"
    "$BUILD/list_test" "$1"
    "$BUILD/engine_test" "$1"
    "$BUILD/sound_test" "$1"
fi
