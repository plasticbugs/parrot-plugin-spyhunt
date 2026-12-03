#!/bin/sh
# build.sh OUT -- the Mac host of the board (host.c), for the compare with MAME
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/../.." && pwd)
sdk=$(dirname "$(find "$kit/sdk" -name swzip.h | head -1)")
cc -std=c11 -O2 -g -Wall -Wextra -Wno-parentheses -DSPY_HOOKS -DARC_ROMS_NO_CARD -I"$here/stub" -I"$kit/src" -I"$kit/lib" -I"$sdk" \
    "$here/host.c" "$here/ref.c" "$kit/src/spy.c" "$kit/src/spysnd.c" "$kit/src/spycsd.c" "$kit/src/spyrom.c" \
    "$kit/lib/z80lite/z80lite.c" "$kit/lib/ay8910/ay8910.c" "$kit/lib/arcade/arcroms.c" "$sdk/swzip.c" -lm -o "$1"
