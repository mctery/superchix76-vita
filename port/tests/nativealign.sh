#!/bin/zsh
# nativealign.sh <levels...>: addresses that the processor of the Vita would not accept in the native functions, in one picture of each track
cd "${0:A:h}/.."; for l in $@; do SCRIPT=tests/input/snap$l.txt tests/snaps.sh al$l > /dev/null; echo "level $l: $(../tools/venv/bin/python -I ../scripts/replay.py tmp/al$l.snap build/sc76.elf --top 1 --alignment | grep 'have to be aligned')"; rm -f tmp/al$l.snap; done; echo done
