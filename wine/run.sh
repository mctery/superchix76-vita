#!/bin/zsh
# run.sh <windows program> [args]: start a program in the project-local, sandboxed Wine prefix.
HERE="${0:A:h}"
PROJ="${HERE:h:h}"
REALHOME="$HOME"
export WINEPREFIX="$HERE/prefix" WINEDEBUG="${WINEDEBUG:--all}"
export WINEDLLOVERRIDES="winemenubuilder.exe=d;mscoree=d;mshtml=d"
export HOME="$HERE/home" TMPDIR="$HERE/tmp/" XDG_CACHE_HOME="$HERE/home"
mkdir -p "$HERE/home" "$HERE/tmp" "$WINEPREFIX"
W=("$HERE"/*.app/Contents/Resources/wine/bin/wine)
exec sandbox-exec -D PROJ="$PROJ" -D HOME="$REALHOME" -f "$HERE/game.sb" "${W[1]}" "$@"
