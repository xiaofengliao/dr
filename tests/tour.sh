#!/bin/sh
set -eu

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
unset SVM_JIT_DISABLE SVM_GC_STRESS SVM_GC_TRACE SVM_JIT_TRACE
program=build/tour/main.b
test "$(head -c4 "$program")" = SVM9

# The walkthrough explains one normal run, including both collection boundaries.
SVM_JIT_TRACE=1 SVM_GC_TRACE=1 timeout 5 ./build/vm "$program" >"$tmp/out" 2>"$tmp/log"
diff -u tests/tour_expected.txt "$tmp/out"
for fn in gain Player.score nextRound; do
    grep -Fq "rules.dr::$fn after 5 calls" "$tmp/log"
done
grep -Fq 'collection=1 freed=19 live=7 ' "$tmp/log"
grep -Fq 'collection=2 freed=6 live=1 ' "$tmp/log"

# Changing the execution mode must preserve the scores and the final six objects reclaimed.
SVM_JIT_DISABLE=1 timeout 5 ./build/vm "$program" >"$tmp/interpreted"
SVM_GC_STRESS=1 timeout 5 ./build/vm "$program" >"$tmp/stress"
diff -u tests/tour_expected.txt "$tmp/interpreted"
diff -u tests/tour_expected.txt "$tmp/stress"
echo 'Tour tests passed'
