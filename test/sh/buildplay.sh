#!/bin/sh
# buildplay.sh OUT [CFLAGS]: the plugin's game loop on the Mac (play.c)
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/../.." && pwd)
out=$1; shift
cc -std=c11 -O2 -g -Wall -Wextra -Wno-parentheses -DPLAY_US=50 -DARC_ROMS_NO_CARD "$@" -I"$here/stub" -I"$kit/src" -I"$kit/lib" -I"$kit/./sdk/firmware/revc/midihello" -I"$kit/sdk/firmware/revc/sdk" \
    "$here/play.c" "$kit/src/game.c" "$kit/src/spyvid.c" "$kit/src/spy.c" "$kit/src/spysnd.c" "$kit/src/spycsd.c" "$kit/src/spyrom.c" \
    "$kit/lib/z80lite/z80lite.c" "$kit/lib/ay8910/ay8910.c" "$kit/lib/arcade/arcdac.c" "$kit/lib/arcade/arclist.c" "$kit/lib/arcade/arcscreen.c" -lm -o "$out"
