#!/bin/zsh
# Build sctest.vpk with the project-local VitaSDK.
set -e
HERE="${0:A:h}"; cd "$HERE"; export VITASDK="${HERE:h}/tools/vitasdk"; export PATH="$VITASDK/bin:$PATH"
mkdir -p build
arm-vita-eabi-gcc -O2 -Wl,-q main.c -o build/app.elf -lSceDisplay_stub -lSceCtrl_stub -lm
vita-elf-create build/app.elf build/app.velf >/dev/null
vita-make-fself -s build/app.velf build/eboot.bin
vita-mksfoex -s TITLE_ID=SCTEST001 "SuperChix toolchain test" build/param.sfo
vita-pack-vpk -s build/param.sfo -b build/eboot.bin build/sctest.vpk
ls -l build/sctest.vpk
