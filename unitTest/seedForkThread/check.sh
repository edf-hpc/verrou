#!/bin/bash
# Seed of the random generators in the child of a fork (--vr-seed-fork) and
# in the threads (--vr-seed-thread). seed: same perturbed sum computed by the
# parent and the child of a fork, or by the main thread then by 4 threads
# whose scheduling changes at random (sched_yield).
VALGRIND=${VALGRIND:-valgrind}
PROG=$PWD/seed
status=0
run() { $VALGRIND --tool=verrou -q --count-op=no --vr-seed=42 --fair-sched=yes "$@" 2> verrou.log | tr '\n' ' '; }
val() { local line=$1 key=$2; echo "$line" | tr ' ' '\n' | grep -A1 -x "$key" | tail -1; }
ok() { echo "OK  $1"; }
ko() { echo "KO  $1: $2"; cat verrou.log; status=1; }

# fork: new seed in the child, reproducible
a=$(run --rounding-mode=random $PROG fork)
b=$(run --rounding-mode=random $PROG fork)
[ "$(val "$a" parent)" != "$(val "$a" child)" ] && ok "fork reset: child different" || ko "fork reset: child different" "$a"
[ "$a" == "$b" ] && ok "fork reset: reproducible" || ko "fork reset: reproducible" "$a / $b"
c=$(run --rounding-mode=random --vr-seed-fork=keep $PROG fork)
[ "$(val "$c" parent)" == "$(val "$c" child)" ] && ok "fork keep: child identical" || ko "fork keep: child identical" "$c"
[ "$(val "$c" parent)" == "$(val "$a" parent)" ] && ok "fork: parent unchanged" || ko "fork: parent unchanged" "$a / $c"

# random_instr: the translations of the child depend on its seed
d=$(run --rounding-mode=random_instr $PROG fork)
[ "$(val "$d" parent)" != "$(val "$d" child)" ] && ok "fork reset random_instr: child different" || ko "fork reset random_instr" "$d"

# files written at the end: %p of the child
rm -f gen-*.exclude
run --gen-exclude=gen-%p.exclude $PROG fork > /dev/null
n=$(ls gen-*.exclude 2> /dev/null | wc -l)
[ "$n" == 2 ] && ok "fork: --gen-exclude=gen-%p.exclude, one file per process" || ko "fork: gen-%p files" "$n file(s)"
rm -f gen-*.exclude

# threads: same results whatever the scheduling
r1=$(run --rounding-mode=random $PROG)
r2=$(run --rounding-mode=random $PROG)
r3=$(run --rounding-mode=random $PROG)
[ "$r1" == "$r2" ] && [ "$r1" == "$r3" ] && ok "per-thread: reproducible" || ko "per-thread: reproducible" "$r1 / $r2 / $r3"
t0=$(val "$r1" thread0); t1=$(val "$r1" thread1)
[ "$t0" != "$t1" ] && ok "per-thread: different generators" || ko "per-thread: different generators" "$r1"
s=$(run --rounding-mode=random --vr-seed-thread=shared $PROG)
[ "$(val "$s" main)" == "$(val "$r1" main)" ] && ok "main thread unchanged (rank 0)" || ko "main thread unchanged" "$r1 / $s"
for backend in "--backend=mcaquad --mca-mode=mca --mca-precision-double=40"; do
    m1=$(run $backend $PROG); m2=$(run $backend $PROG)
    [ "$m1" == "$m2" ] && ok "per-thread mcaquad: reproducible" || ko "per-thread mcaquad" "$m1 / $m2"
done

# deterministic modes: independent of the thread and of the option
e=$(run --rounding-mode=random_det $PROG)
f=$(run --rounding-mode=random_det --vr-seed-thread=shared $PROG)
[ "$e" == "$f" ] && [ "$(val "$e" thread3)" == "$(val "$e" main)" ] && ok "random_det: independent of the threads" \
    || ko "random_det: independent of the threads" "$e / $f"
exit $status
