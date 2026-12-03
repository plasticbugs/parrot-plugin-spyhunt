#!/bin/sh
# mc.sh dump|trace ... -- tools/mame-compare's mame-dump.sh or mame-trace.sh
# for Spy Hunter, whose wheel and pedal are analog. dump.lua sets a field to
# 0 or 1, which an analog field takes as its position, so the script can't
# steer. This runs a copy of the folder with that one line changed: a field
# with the mask FF (the wheel, the pedal) gets the script's whole value.
#
# The copy goes in a fresh folder under TMPDIR each time and stays there
# (about 200 KB): nothing is deleted.
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/../.." && pwd)
what=$1; shift
: "${SH_ROMS:?SH_ROMS: the folder with spyhunt.zip, midssio.zip and midcsd.zip}"
t=$(mktemp -d "${TMPDIR:-/tmp}/spyhunt-mc.XXXXXX")
for f in mame-dump.sh mame-trace.sh trace.lua; do cp "$kit/tools/mame-compare/$f" "$t/$f"; done
sed 's/f:set_value((v & m) ~= 0 and 1 or 0)/f:set_value(m == 0xff and v or ((v \& m) ~= 0 and 1 or 0))/' \
    "$kit/tools/mame-compare/dump.lua" > "$t/dump.lua"
if cmp -s "$kit/tools/mame-compare/dump.lua" "$t/dump.lua"; then
    echo "mc.sh: dump.lua has changed, its line wasn't found" >&2
    exit 1
fi
"$t/mame-$what.sh" "$@" -roms "$SH_ROMS/spyhunt.zip" -roms "$SH_ROMS/midssio.zip" -roms "$SH_ROMS/midcsd.zip"
