#!/bin/zsh
# Double-click to play the unmodified CD edition of SuperChix '76 in a 640x480 window (sandboxed, offline).
# Puts the user's own CD image in drive D the way a disc would be, then ejects it when the game exits.
HERE="${0:A:h}"; CD="$HERE/tmp/cd"; mkdir -p "$CD"
mount | grep -q " $CD " || hdiutil attach -readonly -nobrowse -mountpoint "$CD" "$HERE/../original/image/data.iso" >/dev/null 2>&1
DEV=$(mount | grep " $CD " | sed 's/^\/dev\/\(disk[0-9]*\).*/\1/')
[ -n "$DEV" ] || { echo "CD image could not be mounted"; exit 1; }
ln -sfn ../../tmp/cd "$HERE/prefix/dosdevices/d:"; ln -sfn "/dev/r$DEV" "$HERE/prefix/dosdevices/d::"
cd "$HERE/prefix/drive_c/SuperChix-CD"
# Wine 11.23 under Rosetta crashes at startup without exception tracing, so it stays on and is thrown away.
WINEDEBUG=+seh,+loaddll "$HERE/run.sh" explorer /desktop=chix,640x480 'C:\SuperChix-CD\HotChix2.exe' >/dev/null 2>&1
cd "$HERE"; hdiutil detach "$CD" >/dev/null 2>&1
