#!/bin/zsh
# before.sh <tag> <levels...>: one heavy picture of each track, with the native functions and with the translated ones; without the test recorder's share
cd "${0:A:h}/.."; T=$1; shift
for l in $@; do SCRIPT=tests/input/snap$l.txt tests/snaps.sh ${T}s$l > /dev/null
  ../tools/venv/bin/python -I ../scripts/replay.py tmp/${T}s$l.snap build/sc76.elf --top 160 --translated > tmp/${T}t$l.cost 2>&1; rm -f tmp/${T}s$l.snap
  python3 - $l tmp/${T}t$l.cost tmp/${T}s$l.cost <<'P'
import re, sys
def cost(path):
    t = open(path).read(); return float(re.search(r'about ([\d.]+) million', t).group(1)) - sum(int(c) for c in re.findall(r'(\d+) cycles .*recordDraw', t)) / 1e6
a, b = map(cost, sys.argv[2:]); print('level %s: translated %.2f million cycles (%.1f ms), native %.2f (%.1f ms)' % (sys.argv[1], a, a / .444, b, b / .444))
P
done
