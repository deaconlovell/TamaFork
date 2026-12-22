#!/bin/bash
# Builds the Tama emulator (and its test) from firmware/tama. Needs g++ and SDL2;
# on Windows run it from MSYS2's UCRT64 shell.
#
#   bash tools/emu/tama/build.sh          build the window: tools/emu/tama/tama-emu
#   bash tools/emu/tama/build.sh test     build and run the headless test
#   bash tools/emu/tama/build.sh test DIR    ...and save a PNG of each screen in DIR
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
SRC="$ROOT/firmware/tama"
cd "$HERE"

APP="$SRC/app.cpp $SRC/screens.cpp $SRC/ui.cpp $SRC/input.cpp $SRC/clock.cpp $SRC/settings.cpp $SRC/pet.cpp $SRC/sprite.cpp $SRC/habits.cpp $SRC/room.cpp $SRC/checkin.cpp $SRC/checkin_screens.cpp $SRC/wallet.cpp $SRC/games.cpp $SRC/game_maths.cpp $SRC/game_dino.cpp $SRC/game_clock.cpp $SRC/game_sword.cpp $SRC/game_flip.cpp $SRC/game_frog.cpp $SRC/game_train.cpp $SRC/game_shadow.cpp $SRC/game_shape.cpp $SRC/game_cubes.cpp $SRC/items.cpp $SRC/wear.cpp $SRC/market.cpp $SRC/transition.cpp $SRC/cycle_score.cpp $SRC/bestiary.cpp $SRC/bestiary_screens.cpp $SRC/overlay.cpp $SRC/json.cpp $SRC/net.cpp $SRC/weather_fx.cpp $SRC/music.cpp $SRC/mp3dec.cpp $SRC/musicsync.cpp $SRC/sound.cpp $SRC/tfn.cpp $SRC/book.cpp $SRC/layout.cpp $SRC/notes.cpp $SRC/dict.cpp $SRC/bookstate.cpp $SRC/catalog.cpp $SRC/readerui.cpp $SRC/bookui.cpp $SRC/browse.cpp $SRC/library.cpp $SRC/borrow.cpp $SRC/reading.cpp $SRC/reader_screens.cpp $SRC/emoji.cpp $SRC/fresh.cpp $SRC/tour.cpp $SRC/batlog.cpp"
COMMON="-std=c++17 -O1 -Wall -Wno-unused-function -DTAMA_EMU -I$HERE -I$SRC -I$HERE/../third_party/jpegdec"
JPEG="$HERE/../third_party/jpegdec/JPEGDEC.cpp"   # the picture decoder (bitbank2, Apache-2.0), as on the board
FONT="$ROOT/tools/emu/font.cpp"

# JPEGDEC on its own, quietly (its warnings aren't ours)
[ jpegdec.o -nt "$JPEG" ] || g++ -std=c++17 -O2 -w -c -o jpegdec.o "$JPEG"

if [ "$1" = "test" ]; then
  g++ $COMMON -DTAMA_NO_SLEEP=0 -o core_test tests/core_test.cpp emu_hal.cpp $APP "$FONT" jpegdec.o
  [ -n "$2" ] && mkdir -p "$2"
  ./core_test $2 $3   # $3 = "films": also record animation frames (make_gifs.py turns them into GIFs)
  exit
fi

STATIC=""
case "$(uname -s)" in MINGW*|MSYS*) STATIC="-static-libgcc -static-libstdc++";; esac
g++ $COMMON $(pkg-config --cflags sdl2) -o tama-emu main_sdl.cpp emu_hal.cpp $APP "$FONT" jpegdec.o \
  $(pkg-config --libs sdl2 | sed 's/-mwindows//') $STATIC
mkdir -p shots
# On Windows, put the DLLs it needs beside the program so it also starts with a double-click
if [ -n "$STATIC" ]; then
  BIN="$(dirname "$(which g++)")"
  # MSYS2's SDL2.dll is "sdl2-compat": it loads SDL3.dll at run time (and that needs libiconv)
  for dll in SDL2.dll SDL3.dll libiconv-2.dll libwinpthread-1.dll; do [ -f "$BIN/$dll" ] && cp -u "$BIN/$dll" .; done
fi
echo "built: $HERE/tama-emu"
