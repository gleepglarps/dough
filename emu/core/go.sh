#!/bin/sh
# quick look: run MS milliseconds, catch LG's own error reports. Extra options are passed on.
T=$1; shift; cd "$(dirname "$0")/../.."
timeout ${TO:-60} dump/sim/core.exe ${ST:-dump/sim/state.bin} $T -nand ${ND:-dump/sim/phone.nand} -log dump/sim/io.txt -t 4695d18c -t 4654d6b0 -t 5b28 -t 469e3968 "$@" | cut -c1-${W:-1200}
