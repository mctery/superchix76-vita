#!/bin/zsh
# Double-click to play the PS Vita port of SuperChix '76 in Vita3K
cd "${0:A:h}/emu" || exit 1
cat <<'T'
SuperChix '76 in Vita3K (close the game window to quit)

  Keyboard             Vita              Menu                    Race
  Arrow keys           D-pad             Move between buttons    Left/right: steer
  W A S D              Left stick        Move between buttons    Steer
  X                    Cross             Select                  Accelerate (also E = R)
  Z                    Square            -                       Brake / reverse (also Q = L)
  C                    Circle            Back                    Handbrake
  V                    Triangle          -                       Change camera
  Enter                Start             Next / start the race   Pause
  Right Shift          Select            -                       Horn

  Options page: up/down choose a sound, left/right or X turn it on or off
  Menu buttons can be touched on a Vita, or clicked in Vita3K

T
exec ./Vita3K.app/Contents/MacOS/Vita3K --frontend sdl -r SCHIX0076 > portable/run.log 2>&1
