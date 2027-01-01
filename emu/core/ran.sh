#!/bin/sh
# disassembly with * at every jump target that ran (needs a run with -cov dump/sim/cov.txt):  ran.sh DUMP a|t START END
cd "$(dirname "$0")/../.."; ${PY:-python} -I emu/core/disa.py "$@" | cut -c1-120 | awk 'NR==FNR{c[$1]=1;next}{print (($1 in c)?"*":" ") $0}' dump/sim/cov.txt -
