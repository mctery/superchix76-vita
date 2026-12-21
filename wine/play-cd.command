#!/bin/zsh
HERE="${0:A:h}"; CD="$HERE/tmp/cd"; mkdir -p "$CD"
mount | grep -q " $CD " || hdiutil attach -readonly -nobrowse -mountpoint "$CD" "$HERE/../original/image/data.iso" >/dev/null 2>&1
DEV=$(mount | grep " $CD " | sed 's/^\/dev\/\(disk[0-9]*\).*/\1/')
[ -n "$DEV" ] || { echo "CD image could not be mounted"; exit 1; }
ln -sfn ../../tmp/cd "$HERE/prefix/dosdevices/d:"; ln -sfn "/dev/r$DEV" "$HERE/prefix/dosdevices/d::"
cd "$HERE/prefix/drive_c/SuperChix-CD"
WINEDEBUG=+seh,+loaddll "$HERE/run.sh" explorer /desktop=chix,640x480 'C:\SuperChix-CD\HotChix2.exe' >/dev/null 2>&1
cd "$HERE"; hdiutil detach "$CD" >/dev/null 2>&1
