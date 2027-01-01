#!/bin/sh
# Speed and sameness: bench.sh EXE ...  runs the volume popup with sound and opening a menu (5 s of phone time), prints time and a fingerprint of all memory
cd "$(dirname "$0")/../.."
for e in "$@"; do dump/sim/$e dump/sim/state.bin 146000 -nand dump/sim/phone.nand -from dump/sim/home2.sav -key 141500 27 200 -tap 144200 120 313 100 -tap 145000 210 380 120 -dump dump/sim/bench_$e.bin | grep -a "phone time" | sed "s/^.*time in/$e/;s/instr.*(/(/"; md5sum < dump/sim/bench_$e.bin | cut -c1-12; done
