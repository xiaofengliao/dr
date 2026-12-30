#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
vm=${DR_VM:-./build/vm}
unset SVM_JIT_DISABLE SVM_JIT_TRACE SVM_GC_TRACE

# Identical bytecode, first interpreted and then compiled. Check the trace as
# well as stdout so an accidental fallback cannot pass as a working JIT.
compare() {
    ./build/compiler "$1" "$tmp/test.s" >/dev/null
    ./build/assembler "$tmp/test.s" "$tmp/test.b" >/dev/null
    SVM_JIT_DISABLE=1 SVM_JIT_TRACE=1 timeout 10 "$vm" "$tmp/test.b" > "$tmp/plain" 2>"$tmp/plain.log"
    if grep -Fq '[jit]' "$tmp/plain.log"; then cat "$tmp/plain.log"; exit 1; fi
    SVM_GC_STRESS=1 SVM_JIT_TRACE=1 timeout 10 "$vm" "$tmp/test.b" > "$tmp/native" 2>"$tmp/log"
    diff -u "$tmp/plain" "$tmp/native"
    diff -u - "$tmp/native"
    if grep -Fq '[jit] fallback' "$tmp/log"; then cat "$tmp/log"; exit 1; fi
}

compiled() {
    test "$(grep -Fc "::$1 after ${2:-5} calls" "$tmp/log")" = 1 || {
        echo "expected JIT compilation of $1" >&2
        cat "$tmp/log" >&2
        exit 1
    }
}

compare examples/jit.dr <<'OUT'
45
82
double division by zero
7
OUT
compiled Player.hit

cat > "$tmp/math.dr" <<'DR'
export double rate = 2.5;
export double halve(double n) { return n / 2; }
export double adjust(double n) { rate = n; return rate; }
export class Wallet {
    int coins;
    int charge(int n) { this.coins = this.coins - n; return this.coins; }
}
DR
cat > "$tmp/main.dr" <<'DR'
import { Wallet, halve, rate, adjust } from "./math.dr";
int changes = 0;
int scaled(int n, int divisor) {
    changes = changes + 1;
    return n / divisor;
}
double mixed(double x, int n) {
    double total = 0;
    while (n > 0) {
        double term = (n + x) * rate - 0.5;
        if (term > 0) { total = total + term; }
        n = n - 1;
    }
    return total;
}
double promote(int n) { return n; }
double divide(int x, double y) { return x / y; }
int greater(int x, double y) { return x > y; }
int unordered(double n) {
    double huge = n * n;
    return huge - huge > 1;
}
int overflow(int n) { return n * 2 + 1; }
int fallback(int n) { int[] list = [n]; return list.pop(); }
int main() {
    Wallet a = new Wallet();
    Wallet b = new Wallet();
    b.coins = 25;
    int i = 0;
    while (6 > i) {
        scaled(16, 3);
        mixed(0.5, 3);
        halve(9);
        promote(3);
        divide(2, 1);
        greater(3, 2.0);
        unordered(0.25);
        overflow(5);
        fallback(2);
        a.charge(1);
        i = i + 1;
    }
    print(a.coins);
    print(b.charge(5));
    print(scaled(0 - 7, 2));
    print(scaled(0 - 2147483647 - 1, 0 - 1));
    print(overflow(2147483647));
    print(mixed(0.5, 3));
    adjust(1);
    print(mixed(0.5, 3));
    print(mixed(0.0 - 1.5, 3));
    print(halve(7));
    print(promote(7) / 2);
    print(divide(7, 2.0));
    print(greater(0 - 1, 0.0 - 1.5));
    print(greater(2, 2.0));
    print(unordered(1.0e308));
    try { print(scaled(1, 0)); } catch (Error e) { print(e.message); }
    print(changes);
    try { print(divide(1, (0.0 - 1.0) * 0)); } catch (string e) { print(e); }
    print(divide(1, 4));
    print(fallback(42));
    return 0;
}
DR
compare "$tmp/main.dr" <<'OUT'
-6
20
-3
-2147483648
-1
17.25
6
1
3.5
3.5
3.5
1
0
0
integer division by zero
9
double division by zero
0.25
42
OUT
for name in Wallet.charge scaled mixed halve promote divide greater unordered overflow; do compiled "$name"; done
if grep -Fq '::fallback ' "$tmp/log"; then exit 1; fi

# The first six calls run while later is uninitialized. Unused branches must
# still work and the guard must not suppress an actual initialization error.
cat > "$tmp/guard.dr" <<'DR'
int get(int enabled) {
    if (enabled) { return later; }
    return 7;
}
int warmup() {
    int i = 0;
    while (5 > i) { print(get(0)); i = i + 1; }
    try { get(1); } catch (Error e) { print("not initialized"); }
    return 1;
}
int start = warmup();
int later = 42;
int main() {
    print(get(1));
    return 0;
}
DR
compare "$tmp/guard.dr" <<'OUT'
7
7
7
7
7
not initialized
42
OUT
compiled get 7

# A timer may enter native code with no caller frame. It must discard the
# return value and isolate a failure without repeating side effects.
cat > "$tmp/timer.dr" <<'DR'
int count = 0;
int tick(int step) { count = count + 1; return 10 / step; }
int finish() { print(count); return 0; }
int main() {
    int i = 0;
    while (5 > i) { setTimeout(tick, 0, 1); i = i + 1; }
    setTimeout(tick, 0, 0);
    setTimeout(tick, 0, 1);
    setTimeout(finish, 1);
    return 0;
}
DR
compare "$tmp/timer.dr" <<'OUT'
7
OUT
compiled tick
grep -Fq 'failed: integer division by zero' "$tmp/log"
echo 'JIT tests passed'
