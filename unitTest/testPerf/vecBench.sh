#!/bin/bash
# Cost of the packed operations under verrou (vecKernel.c), in ns per element.
# usage: ./vecBench.sh [iterations]
# environment: VERROU (default: verrou), the command which runs verrou;
#              MODES (default: nearest upward random random_det nearness);
#              BINS (default: all the vecKernel binaries).
VERROU=${VERROU:-verrou}
MODES=${MODES:-"nearest upward random random_det nearness"}
BINS=${BINS:-"vecKernel-DOUBLE-AVX vecKernel-DOUBLE-SSE vecKernel-DOUBLE-SCAL vecKernel-FLOAT-AVX vecKernel-FLOAT-SSE vecKernel-FLOAT-SCAL"}
ITER=${1:-20}

make -s vec || exit 1
printf "%-22s %-11s %7s %7s %7s %7s %7s\n" binary mode add sub mul div sqrt
for bin in $BINS; do
  for mode in $MODES; do
    res=$($VERROU --rounding-mode=$mode --vr-seed=42 ./$bin $ITER 2>/dev/null | awk '/ns\/elem/{printf "%7s ", $2}')
    printf "%-22s %-11s %s\n" $bin $mode "$res"
  done
done
