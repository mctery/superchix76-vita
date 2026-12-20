#!/bin/zsh
# decompile.sh <binary> <out.c>: Ghidra headless analysis and decompilation. Settings, caches, temporary files and the
# Ghidra project all stay in this folder (XDG_* for the launcher, the application.* properties for Ghidra itself).
H="${0:A:h}"; IN="${1:A}"; OUT="${2:A}"; N="${OUT:t:r}"
export JAVA_HOME=$(echo "$H"/jdk/*/Contents/Home); G=$(echo "$H"/ghidra/ghidra_*)
export XDG_CONFIG_HOME="$H/ghidra_home/config" XDG_CACHE_HOME="$H/ghidra_home/cache" TMPDIR="$H/ghidra_home/tmp"
mkdir -p "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$TMPDIR" "$H/ghidra_projects/$N"
P="$G/support/launch.properties"; grep -q '^VMARGS=-Dapplication.settingsdir' "$P" || printf 'VMARGS=-Dapplication.settingsdir=%s\nVMARGS=-Dapplication.cachedir=%s\nVMARGS=-Dapplication.tempdir=%s\nVMARGS=-Djava.io.tmpdir=%s\n' "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$TMPDIR" "$TMPDIR" >> "$P"
exec "$G/support/analyzeHeadless" "$H/ghidra_projects/$N" "$N" -import "$IN" -overwrite -scriptPath "$H/ghidra_scripts" -postScript DecompileAll.java "$OUT"
