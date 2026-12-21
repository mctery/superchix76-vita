#!/bin/zsh
# regen.sh: translate the game again and build (in the background); the result is in tmp/build.out
cd "${0:A:h}/.."; ../tools/venv/bin/python generate_sc76.py --module sc76 --game ../original/game/_dir0 --out generated/sc76 > tmp/gen.out 2>&1
touch src/port/fastdraw.cpp src/port/fastlight.cpp src/port/fastlamps.cpp src/port/fastmesh.cpp src/port/fastworld.cpp src/port/fastload.cpp src/port/fastgame.cpp src/port/pace.cpp
../tools/venv/bin/python build.py --release -j 8 > tmp/build.out 2>&1; echo done >> tmp/build.out
