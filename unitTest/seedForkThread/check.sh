#!/bin/bash
# Seed of the random generators in the child of a fork (--vr-seed-fork) and
# in the threads (--vr-seed-thread). seed: same perturbed sum computed by the
# parent and the child of a fork, or by the main thread then by 4 threads
# whose scheduling changes at random (sched_yield).
# Output files with fork (forkout): one file per process, see vr_output.h.
VALGRIND=${VALGRIND:-valgrind}
PROG=$PWD/seed
FORKOUT=$PWD/forkout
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
# Output files with fork: traces, backtraces and IOMatch
out_run() { rm -rf out && mkdir out && (cd out && printf '*\t*\n' > trace.include \
    && printf 'cmatch: before *\ncmatch: child *\ncmatch: parent *\n%s\n' "$1" > io.script \
    && shift && $VALGRIND --tool=verrou -q --IOmatch-clr=io.script --gen-backtrace=bt "$@" > out.txt 2> ../verrou.log); }
fname() { ls out/$1 2> /dev/null | sed -n ${2}p; }   # n-th file (sorted by pid)
count() { ls out/$1 2> /dev/null | wc -l; }
check() { [ "$2" == "$3" ] && ok "$1" || ko "$1" "got '$2', expected '$3'"; }

out_run "" --trace=trace.include --output-trace-rep=tr $FORKOUT
check "fork trace bb_cover: files per process" "$(count 'tr/trace_bb_cov.log-*') $(count 'tr/trace_bb_info.log-*')" "2 2"
check "fork IOMatch, gen-backtrace: files per process" "$(count 'io.script.log-*') $(count 'bt/backInfo-*') $(count 'bt/backAddrInfo-*')" "2 2 2"
pid=$(grep -l "match \[1\]: child" out/io.script.log-* | sed 's/.*-//')
ppid=$(grep -l "match \[2\]: parent" out/io.script.log-* | sed 's/.*-//')
pinfo=out/tr/trace_bb_info.log-$ppid; cinfo=out/tr/trace_bb_info.log-$pid
pcov=out/tr/trace_bb_cov.log-$ppid; ccov=out/tr/trace_bb_cov.log-$pid
check "fork IOMatch: log of the child without the lines of the parent" \
    "$(grep -c 'cmatch pattern' out/io.script.log-$pid) $(grep -c 'match \[1\]: child' out/io.script.log-$pid)" "0 1"
check "fork IOMatch: log of the parent without the lines of the child" \
    "$(grep -c 'cmatch pattern' out/io.script.log-$ppid) $(grep -c 'match \[1\]' out/io.script.log-$ppid)" "3 0"
# blocks of a function in an info file: their number depends on the compiler
fn() { grep -c " : $1 : " $2; }
has() { [ "$(fn $1 $2)" -gt 0 ] && echo yes || echo no; }
check "fork trace: info of the parent (before_fork, child_only, parent_only)" \
    "$(has before_fork $pinfo) $(has child_only $pinfo) $(has parent_only $pinfo)" "yes no yes"
check "fork trace: info of the child (copy of the parent at the fork)" \
    "$(has before_fork $cinfo) $(has child_only $cinfo) $(has parent_only $cinfo) $(fn before_fork $cinfo)" \
    "yes yes no $(fn before_fork $pinfo)"
n=$(grep -n " : before_fork : " $pinfo | tail -1 | cut -d: -f1)
[ -n "$n" ] && cmp -s <(head -$n $pinfo) <(head -$n $cinfo) && ok "fork trace: info of the child begins with the info of the parent" \
    || ko "fork trace: info of the child begins with the info of the parent" "$n lines"
check "fork trace: one cover-0 per file" "$(grep -c '^cover-' $pcov) $(head -1 $pcov) $(grep -c '^cover-' $ccov) $(head -1 $ccov)" "1 cover-0 1 cover-0"
addrs() { grep " : $1 : " $2 | cut -d'|' -f1 | sort -u; }
covered() { grep -q -F -f <(addrs $1 $cinfo | sed 's/$/|/') $2 && echo yes || echo no; }
check "fork trace: counters reset in the child (before_fork not covered)" "$(covered before_fork $ccov) $(covered child_only $ccov)" "no yes"
check "fork IOMatch: counts of the patterns reset in the child" \
    "$(sed -n '/match pattern count/,$p' out/io.script.log-$pid | tr -s '\t\n' '  ')" "match pattern count 0 : before * 1 : child * 0 : parent * "
check "fork trace: before_fork covered by the parent" "$(covered before_fork $pcov) $(covered child_only $pcov)" "yes no"

# dump of the cover before the fork (IOMatch): the numbers of the child restart from 0
rm -rf out && mkdir out && (cd out && printf '*\t*\n' > trace.include \
    && printf 'cmatch: before *\napply: dump_cover\ncmatch: child *\ncmatch: parent *\n' > io2.script \
    && $VALGRIND --tool=verrou -q --IOmatch-clr=io2.script --trace=trace.include --output-trace-rep=tr $FORKOUT > /dev/null 2> ../verrou.log)
pid=$(grep -l "match \[1\]: child" out/io2.script.log-* | sed 's/.*-//')
ppid=$(grep -l "match \[2\]: parent" out/io2.script.log-* | sed 's/.*-//')
check "fork trace, dump before the fork: covers of the parent and of the child" \
    "$(grep '^cover-' out/tr/trace_bb_cov.log-$ppid | tr '\n' ' ')/ $(grep '^cover-' out/tr/trace_bb_cov.log-$pid | tr '\n' ' ')" "cover-0 cover-1 / cover-0 "

out_run "" --trace=trace.include --output-trace-rep=tr --trace-type=back_cover $FORKOUT
check "fork trace back_cover: files per process" \
    "$(count 'tr/backCoverInfo-*') $(count 'tr/backAddrInfo-*') $(count 'tr/bbAddrInfo-*')" "2 2 2"
check "fork trace back_cover: one cover-0 per file" \
    "$(head -1 $(fname 'tr/backCoverInfo-*' 1)) $(head -1 $(fname 'tr/backCoverInfo-*' 2)) $(cat out/tr/backCoverInfo-* | grep -c '^cover-')" "cover-0 cover-0 2"

# a child which calls exec creates no file
out_run "" --trace=trace.include --output-trace-rep=tr $FORKOUT exec
check "fork + exec: no file of the child" \
    "$(count 'tr/trace_bb_cov.log-*') $(count 'tr/trace_bb_info.log-*') $(count 'io.script.log-*') $(count 'bt/backInfo-*')" "1 1 1 1"

# name without %p: the child does not write in the file of the parent
out_run "dump-stdout: dump.stdout" --gen-exclude=gen.exclude $FORKOUT
check "fork, name without %p: file of the parent only" \
    "$(grep -c before out/dump.stdout) $(grep -c parent out/dump.stdout) $(grep -c child out/dump.stdout)" "1 1 0"
check "fork, name without %p: warnings of the child" \
    "$(grep -c 'Warning: --IOmatch-clr=dump.stdout: the name does not depend on the pid' verrou.log) $(grep -c 'Warning: --gen-exclude=gen.exclude: the name does not depend on the pid' verrou.log)" "1 1"

# counters of the operations and of the denormals: the child counts only its
# own operations (child_only: 2000 iterations of 2 add, 1 mul, 1 div)
# (-v: the seed of the child is printed, with the pid of the child)
$VALGRIND --tool=verrou -v --count-op=yes --count-denorm=yes $FORKOUT > /dev/null 2> verrou.log
cpid=$(grep "Seed of the child process" verrou.log | sed 's/^==\([0-9]*\)==.*/\1/')
adds() { grep "^==$1==" verrou.log | grep -A1 "^==$1==  add" | grep "dbl" | sed 's/.*dbl *\([0-9]*\).*/\1/' | tr '\n' ' '; }
ppid=$(grep -o "^==[0-9]*==" verrou.log | tr -d = | grep -v -x "$cpid" | head -1)
check "fork: counters of the operations and of the denormals reset in the child" "$(adds $cpid)/ $(adds $ppid)" "4000 4000 / 8000 8000 "

rm -rf out
exit $status
