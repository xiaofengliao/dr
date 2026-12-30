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
    printf '%s\n' "$1" > "$tmp/invalid.dr"
    if ./build/compiler "$tmp/invalid.dr" "$tmp/test.s" 2>"$tmp/error"; then
        echo "unexpected compile success: $1" >&2
        exit 1
    fi
    grep -Fq "$2" "$tmp/error" || { cat "$tmp/error" >&2; exit 1; }
}

check examples/classes.dr SVM7 <<'OUT'
Alice
19
Bob
25
OUT

check examples/methods.dr SVM7 <<'OUT'
Alice
18
19
25
OUT

check tests/methods.dr SVM7 <<'OUT'
1
6
18
8
9
OUT

check tests/classes.dr SVM7 <<'OUT'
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
cat > "$tmp/lib.dr" <<'DR'
class Pair { int left; int right; int read() { return this.right; } }
export int readPair() {
    Pair p = new Pair();
    p.right = 8;
    return p.read();
}
DR
cat > "$tmp/main.dr" <<'DR'
import { readPair } from "./lib.dr";
class Pair { string text; }
int main() {
    Pair p = new Pair();
    p.text = "local";
    print(p.text);
    print(readPair());
    return 0;
}
DR
check "$tmp/main.dr" SVM7 <<'OUT'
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
echo 'class A { int f(){return 1;} } int main(){ A a; print(a.f()); }' > "$tmp/no_receiver.dr"
compile "$tmp/no_receiver.dr"
if ./build/vm "$tmp/test.b" 2>"$tmp/error"; then
    echo "unexpected success calling a method on null" >&2
    exit 1
fi
grep -Fq 'method call on null instance' "$tmp/error"

echo 'class A { int x; } int main(){ A a; print(a.x); }' > "$tmp/null.dr"
compile "$tmp/null.dr"
if ./build/vm "$tmp/test.b" 2>"$tmp/error"; then
    echo "unexpected success reading a null reference" >&2
    exit 1
fi
grep -Fq 'field access on null instance' "$tmp/error"

echo 'int main(){ print(6 * 7); return 0; }' > "$tmp/plain.dr"
check "$tmp/plain.dr" SVM6 <<'OUT'
42
OUT
check examples/modules/main.dr SVM8 <<'OUT'
11
20
30
40
4
4
OUT

# Two distinct classes called Item both occupy class slot zero.
cat > "$tmp/items.dr" <<'DR'
export int count = 0;
export double[] samples = [1.0, 2.0];
export int done() { print("done"); return 0; }
int secret = 7;
class Private {}
export class Item {
    int n;
    Item(int n) { this.n = n; count = count + 1; }
    Item add(int delta) { this.n = this.n + delta; return this; }
    int score() { return this.n + secret; }
}
export type factory = Item;
export Item first = new Item(1);
export Item echo(Item arg) { return arg; }
DR
cat > "$tmp/other.dr" <<'DR'
export class Item { int score() { return 99; } }
DR
cat > "$tmp/main.dr" <<'DR'
import * as api from "./items.dr";
import * as other from "./other.dr";
import { Item, first, echo, factory } from "././items.dr";
class Box {
    module lib;
    type ctor;
    Item item;
    object make(int x) { return new this.ctor(x); }
}
class Local { int score() { return 42; } }
type choose(int n) { if (n) { return Local; } return other.Item; }
module identity(module m) { return m; }
module alias = identity(api);
int main() {
    Box box = new Box();
    box.lib = alias;
    box.ctor = Item;
    box.item = box.make(3);
    print(box.item.add(2).score());
    object objectRef = new factory(4);
    objectRef.n = 6;
    print(objectRef.score());
    echo(first).n = 8;
    print(api.first.n);
    print(box.lib.count);
    api.samples[0] = 5;
    print(api.samples[0] / 2);
    setTimeout(api.done, 0);
    print(new (choose(1))().score());
    print(new (choose(0))().score());
    return 0;
}
DR
check "$tmp/main.dr" SVM8 <<'OUT'
12
13
8
3
2.5
42
99
done
OUT

reject 'import { Private } from "./items.dr"; int main(){return 0;}' "does not export"
reject 'import { Item } from "./items.dr"; int main(){new Item();}' "wrong argument count"
reject 'import { Item } from "./items.dr"; int main(){new Item("bad");}' "argument type mismatch"
reject 'import { Item } from "./items.dr"; int main(){new Item(1).missing();}' "unknown method"
reject 'import { Item } from "./items.dr"; int main(){new Item(1).n = "x";}' "field type mismatch"
reject 'import * as api from "./items.dr"; int main(){api.count = 5;}' "read-only"
reject 'import * as api from "./items.dr"; int main(){new api();}' "new requires a class value"
reject 'class A {} int main(){type c = new A();}' 'initializer type mismatch'
reject 'class A {} int main(){module m = A;}' 'initializer type mismatch'

runtimeReject() {
    printf '%s\n' 'import * as api from "./items.dr"; import * as other from "./other.dr";' \
        'import { Item, echo } from "./items.dr";' "int main(){ $1 return 0; }" > "$tmp/bad.dr"
    compile "$tmp/bad.dr"
    if ./build/vm "$tmp/test.b" 2>"$tmp/error"; then
        echo "unexpected runtime success: $1" >&2
        exit 1
    fi
    grep -Fq "$2" "$tmp/error" || { cat "$tmp/error" >&2; exit 1; }
}

runtimeReject 'print(api.secret);' "does not export"
runtimeReject 'Item wrong = new other.Item();' "class mismatch"
runtimeReject 'echo(new other.Item());' "class mismatch"
runtimeReject 'type t = api.count;' "type mismatch"
runtimeReject 'type t; new t();' "non-null class"
runtimeReject 'type t = Item; new t("bad");' "expected int"
runtimeReject 'object x = new Item(1); x.n = "bad";' "expected int"
runtimeReject 'api.samples[1] = "bad";' "expected double"
runtimeReject 'api.echo();' "wrong argument count"
runtimeReject 'object x = new Item(1); x.missing();' "unknown method"

# Namespace-only packages also use SVM8. Preserve live binding initialization checks.
echo 'import * as b from "./b.dr"; export int x = b.y; int main(){return 0;}' > "$tmp/a.dr"
echo 'import * as a from "./a.dr"; export int y = a.x;' > "$tmp/b.dr"
compile "$tmp/a.dr"
test "$(head -c4 "$tmp/test.b")" = SVM8
if ./build/vm "$tmp/test.b" 2>"$tmp/error"; then exit 1; fi
grep -Fq 'accessed before initialization' "$tmp/error"

echo 'Class tests passed'
