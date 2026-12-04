#!/bin/bash
# Cost of the packed operations under verrou (vecKernel.c), in ns per element.
# usage: ./vecBench.sh [iterations]
# environment: VERROU (default: verrou), the command which runs verrou;
#              MODES (default: nearest upward random random_det nearness);
#              BINS (default: all the vecKernel binaries of the architecture).
VERROU=${VERROU:-verrou}
MODES=${MODES:-"nearest upward random random_det nearness"}
if [ "$(uname -m)" = x86_64 ]; then KINDS="AVX SSE SCAL"; else KINDS="VEC SCAL"; fi
BINS=${BINS:-$(for t in DOUBLE FLOAT; do for k in $KINDS; do echo -n "vecKernel-$t-$k "; done; done)}
ITER=${1:-20}

make -s vec || exit 1
printf "%-22s %-11s %7s %7s %7s %7s %7s\n" binary mode add sub mul div sqrt
for bin in $BINS; do
  for mode in $MODES; do
    res=$($VERROU --rounding-mode=$mode --vr-seed=42 ./$bin $ITER 2>/dev/null | awk '/ns\/elem/{printf "%7s ", $2}')
    printf "%-22s %-11s %s\n" $bin $mode "$res"
  done
done
