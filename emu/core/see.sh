#!/bin/sh
# go.sh plus the code around the stopping point
D="dump/sim/see.bin"
cd "$(dirname "$0")/../.."; sh emu/core/go.sh "$@" -dump "$D" | ${PY:-python} -I emu/core/around.py "$D" | cut -c1-1000
