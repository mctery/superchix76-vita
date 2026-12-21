#!/bin/zsh
cd "${0:A:h}/.."; T=$1; shift
for l in $@; do echo "=== level $l"; tests/ab.sh tests/input/rec${l}s.txt ${T}l$l 100 ${BUILD:-build/eboot.bin} 2>&1 | grep -v "cars off by"; SCRIPT=tests/input/snap$l.txt tests/snaps.sh ${T}s$l; done
