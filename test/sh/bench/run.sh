#!/bin/sh
# run.sh ELF ROMS_DIR LISTS [armcount options] -- the bench on the M33's
# model. ROMS_DIR has the decoded ROMs (ROMS_OUT=dir host spyhunt.zip 0:
# test/sh/host.c). They're loaded one by one, because the zip, with the
# clones' ROMs in it, is too big for the RAM beside the plugin. PYTHON: a
# Python 3 with unicorn (tools/armcount).
set -e
[ $# -ge 3 ] || { echo "usage: run.sh ELF ROMS_DIR LISTS [armcount options]" >&2; exit 2; }
elf=$1; dir=$2; n=$3
shift 3
have=$(arm-none-eabi-nm "$elf")
load=
for s in spy_rom spy_snd_rom spy_csd_rom vid_bg vid_spr vid_alpha vid_alpha_pen; do
    if echo "$have" | grep -q " $s\$"; then load="$load --load $s=$dir/$s"; fi
done
"${PYTHON:-python3}" "$(dirname "$0")/../../../tools/armcount/armcount.py" "$elf" $load --lists "$n" --from 2 "$@"
