#!/bin/sh
set -eu

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

compile() {
    ./build/compiler "$1" "$tmp/test.s" >/dev/null
    ./build/assembler "$tmp/test.s" "$tmp/test.b" >/dev/null
}

check() {
    compile "$1"
    test "$(head -c4 "$tmp/test.b")" = "$2"
    ./build/vm "$tmp/test.b" > "$tmp/actual"
    diff -u - "$tmp/actual"
}

reject() {
    printf '%s\n' "$1" > "$tmp/invalid.src"
    if ./build/compiler "$tmp/invalid.src" "$tmp/test.s" 2>"$tmp/error"; then
        echo "unexpected compile success: $1" >&2
        exit 1
    fi
    grep -Fq "$2" "$tmp/error" || { cat "$tmp/error" >&2; exit 1; }
}

check examples/classes.src SVM7 <<'OUT'
Alice
19
Bob
25
OUT

check examples/methods.src SVM7 <<'OUT'
Alice
18
19
25
OUT

check tests/methods.src SVM7 <<'OUT'
1
6
18
8
9
OUT

check tests/classes.src SVM7 <<'OUT'
null
[]
default
0
42
3.5
[1, 42]
<Node>
OUT

# A class name belongs to its own module. Only the exported scalar crosses the boundary.
cat > "$tmp/lib.src" <<'DR'
class Pair { int left; int right; int read() { return this.right; } }
export int readPair() {
    Pair p = new Pair();
    p.right = 8;
    return p.read();
}
DR
cat > "$tmp/main.src" <<'DR'
import { readPair } from "./lib.src";
class Pair { string text; }
int main() {
    Pair p = new Pair();
    p.text = "local";
    print(p.text);
    print(readPair());
    return 0;
}
DR
check "$tmp/main.src" SVM7 <<'OUT'
local
8
OUT

reject 'class A {} class A {} int main(){return 0;}' 'duplicate class'
reject 'class A { int x; string x; } int main(){return 0;}' 'duplicate field'
reject 'class A { Missing x; } int main(){return 0;}' 'unknown class'
reject 'int main(){ new Missing(); }' 'unknown class'
reject 'class A {} int main(){ A a = new A(); print(a.x); }' 'unknown field'
reject 'class A { int x; } int main(){ A a = new A(); a.x = "bad"; }' 'field type mismatch'
reject 'class A {} class B {} int main(){ A a = new B(); }' 'initializer type mismatch'
reject 'class A {} export A a = new A(); int main(){return 0;}' 'cannot export'
reject 'int main(){ int a = 1; a.x = 2; }' 'requires a class instance'
reject 'class A {} int main(){ A a = new A(1); }' 'default constructor takes no arguments'
reject 'class A { B() {} } int main(){return 0;}' 'constructor name must match'
reject 'class A { int A() { return 0; } } int main(){return 0;}' 'constructor cannot declare'
reject 'class A { A() {} A(int n) {} } int main(){return 0;}' 'duplicate constructor'
reject 'class A { A(){return this;} } int main(){return 0;}' 'constructor cannot return'
reject 'class A { A(int n) {} } int main(){new A();}' 'wrong argument count'
reject 'class A { A(int n) {} } int main(){new A("x");}' 'argument type mismatch'
reject 'class A { int n; int n(){return 0;} } int main(){return 0;}' 'duplicate member'
reject 'class A { int f(){return 1;} int f(){return 2;} } int main(){return 0;}' 'duplicate member'
reject 'class A {} int main(){new A().missing();}' 'unknown method'
reject 'class A { int f(){return 1;} } int main(){new A().f(1);}' 'wrong argument count'
reject 'class A { int f(int n){return n;} } int main(){new A().f("x");}' 'argument type mismatch'
reject 'class A { int f(){return this;} } int main(){return 0;}' 'return type mismatch'
reject 'class A { A(){this = new A();} } int main(){return 0;}' 'cannot assign to this'
reject 'int main(){print(this);}' 'this is only available'
reject 'int main(){int n = 1; n.f();}' 'method call requires a class instance'

# Calling a method on null must fail even if its body never reads a field.
echo 'class A { int f(){return 1;} } int main(){ A a; print(a.f()); }' > "$tmp/no_receiver.src"
compile "$tmp/no_receiver.src"
if ./build/vm "$tmp/test.b" 2>"$tmp/error"; then
    echo "unexpected success calling a method on null" >&2
    exit 1
fi
grep -Fq 'method call on null instance' "$tmp/error"

echo 'class A { int x; } int main(){ A a; print(a.x); }' > "$tmp/null.src"
compile "$tmp/null.src"
if ./build/vm "$tmp/test.b" 2>"$tmp/error"; then
    echo "unexpected success reading a null reference" >&2
    exit 1
fi
grep -Fq 'field access on null instance' "$tmp/error"

echo 'int main(){ print(6 * 7); return 0; }' > "$tmp/plain.src"
check "$tmp/plain.src" SVM6 <<'OUT'
42
OUT
echo 'Class tests passed'
