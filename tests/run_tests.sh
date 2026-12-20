#!/usr/bin/env bash
# Plays many games and checks that the rules always hold.
cd "$(dirname "$0")/.." || exit 1
BIN=./musical_chairs
pass=0; fail=0
check() { if eval "$2"; then echo "  PASS  $1"; pass=$((pass+1)); else echo "  FAIL  $1"; fail=$((fail+1)); fi; }

echo "1. Rules, with locks"
for n in 2 3 5 8 32; do
    out=$($BIN -n $n --speed 0.01)
    check "$n players: $((n-1)) rounds"     "[ $(grep -c -- '--- Round' <<<"$out") -eq $((n-1)) ]"
    check "$n players: $((n-1)) go out"     "[ $(grep -c 'is OUT' <<<"$out") -eq $((n-1)) ]"
    check "$n players: exactly 1 winner"    "[ $(grep -c 'WINS' <<<"$out") -eq 1 ]"
    check "$n players: all threads joined"  "[ $(grep -c 'joined' <<<"$out") -eq $n ]"
    check "$n players: no shared chair"     "[ $(grep -c 'RACE CONDITION' <<<"$out") -eq 0 ]"
done

echo "2. Safe mode against no-locks mode (100 games each)"
out=$($BIN --compare 100)
echo "$out" | sed 's/^/       /'
check "with locks: 0 broken rounds"          "[ $(awk '/semaphore/{print $5}' <<<"$out") -eq 0 ]"
check "without locks: races really happen"   "[ $(awk '/no locks/{print $4}' <<<"$out") -gt 0 ]"

echo "3. Wrong input is refused"
for bad in "-n 1" "-n 99" "-n abc" "-m fast" "-s 0"; do
    check "refuses $bad" "! $BIN $bad >/dev/null 2>&1"
done

echo "4. ThreadSanitizer (finds hidden data races)"
mkdir -p build-tsan
if gcc -std=c11 -g -O1 -fsanitize=thread -Iinclude src/*.c -o build-tsan/mc -pthread 2>/dev/null; then
    out=$(build-tsan/mc -n 6 --speed 0.02 2>&1)
    if grep -q "unexpected memory mapping" <<<"$out"; then
        echo "  SKIP  ThreadSanitizer does not run on this kernel"
    else
        check "no data race in safe mode" "! grep -q 'WARNING: ThreadSanitizer' <<<\"\$out\" && grep -q WINS <<<\"\$out\""
    fi
else
    echo "  SKIP  ThreadSanitizer is not installed"
fi

echo; echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
