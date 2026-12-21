#!/bin/zsh
cd "${0:A:h}"; T=$1; shift; F=(); if [ $# -gt 0 ]; then for n in "$@"; do F+=(tmp/shots/${T}_$n.jpg); done; else F=(tmp/shots/${T}_*.jpg(Om)); fi
../tools/venv/bin/python ../scripts/sheet.py tmp/shots/sheet.png $F
