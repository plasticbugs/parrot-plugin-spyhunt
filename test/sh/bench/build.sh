#!/bin/sh
# build.sh OUT.elf [CFLAGS] -- the bench, with the plugin's own compiler options
set -e
[ $# -ge 1 ] || { echo "usage: build.sh OUT.elf [CFLAGS]" >&2; exit 2; }
case $1 in /*) out=$1 ;; *) out=$PWD/$1 ;; esac
shift
cd "$(dirname "$0")/../../.."
tools/armcount/build.sh "$out" test/sh/bench/game.c src/spyrom.c \
    --hot src/spy.c src/spysnd.c src/spycsd.c src/spyvid.c src/game.c lib/z80lite/z80lite.c lib/ay8910/ay8910.c \
    lib/arcade/arcdac.c lib/arcade/arclist.c lib/arcade/arcscreen.c \
    -- -Isrc -Itest/sh -Isdk/firmware/revc/midihello -O2 "$@"
