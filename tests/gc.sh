#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
vm=${DR_VM:-./build/vm}
unset SVM_GC_TRACE SVM_GC_STRESS

compile() {
    ./build/compiler "$1" "$tmp/test.s" >/dev/null
    ./build/assembler "$tmp/test.s" "$tmp/test.b" >/dev/null
}

check() {
    compile "$1"
    timeout 10 "$vm" "$tmp/test.b" >"$tmp/out"
    diff -u - "$tmp/out"
}

check examples/gc.dr <<'OUT'
0
10
3
0
OUT

# Non-entry globals, instance fields, array elements and map values are strong.
cat > "$tmp/lib.dr" <<'DR'
export class Node {
    Node next;
    int n;
    Node(int n) { this.n = n; }
}
map<string, Node> saved;
export int store(Node node) { saved["node"] = node; return 0; }
export int read() { return saved["node"].next.n; }
export int drop() { return saved.clear(); }
DR
cat > "$tmp/main.dr" <<'DR'
import { Node, store, read, drop } from "./lib.dr";
int cycle() {
    Node a = new Node(10);
    Node b = new Node(20);
    a.next = b;
    b.next = a;
    return store(a);
}
int collectDuringCall() { gc(); return 7; }
int sum(Node a, int b) { return a.n + b; }
int fail() { Node trash = new Node(91); throw "caught"; }
int main() {
    cycle();
    gc();
    print(read());
    drop();
    gc();
    Node local = new Node(8);
    print(sum(new Node(3), collectDuringCall()));
    print(local.n);
    try { print(sum(new Node(9), fail())); }
    catch (Error e) { gc(); print(e.message); }
    print(local.n);
    return 0;
}
DR
check "$tmp/main.dr" <<'OUT'
20
10
8
caught
8
OUT
SVM_GC_STRESS=1 timeout 10 "$vm" "$tmp/test.b" >"$tmp/stress"
diff -u "$tmp/out" "$tmp/stress"

# A cancelled timer is no longer a root, even before libuv releases the handle.
# An already queued callback and a running one-shot both retain their arguments.
cat > "$tmp/timers.dr" <<'DR'
class Actor {
    int id;
    Actor(int id) { this.id = id; }
    int visit(Actor guest) {
        gc();
        print(this.id + guest.id);
        return 0;
    }
}
int schedule(int ms) {
    Actor host = new Actor(40);
    return setTimeout(host.visit, ms, new Actor(2));
}
int collectLater() { print(gc()); return 0; }
int main() {
    int pending = schedule(50000);
    print(gc());
    clearTimeout(pending);
    print(gc());
    setTimeout(collectLater, 0);
    schedule(0);
    setTimeout(collectLater, 5);
    return 0;
}
DR
check "$tmp/timers.dr" <<'OUT'
0
2
0
42
2
OUT

# Four different unreachable objects in a cycle. Popped stack slots are not roots.
cat > "$tmp/graph.dr" <<'DR'
class Group {
    string label;
    map<int, Group> peers;
    Group[] members;
}
int make() {
    Group group = new Group();
    group.peers[1] = group;
    group.members.push(group);
    return 0;
}
int main() {
    make();
    print(gc());
    print(gc());
    return 0;
}
DR
check "$tmp/graph.dr" <<'OUT'
4
0
OUT

# Deep reachability must not recurse on the native stack.
cat > "$tmp/deep.dr" <<'DR'
class Link { Link next; }
int build() {
    Link head;
    int i = 0;
    while (50000 > i) {
        Link node = new Link();
        node.next = head;
        head = node;
        i = i + 1;
    }
    return gc();
}
int main() {
    print(build());
    print(gc());
    return 0;
}
DR
check "$tmp/deep.dr" <<'OUT'
0
50000
OUT

# No explicit gc() calls. Repeated temporary allocations must trigger real sweeps.
cat > "$tmp/auto.dr" <<'DR'
class Temp { string label; }
int main() {
    int i = 0;
    Temp item;
    while (50000 > i) {
        item = new Temp();
        item.label = "temporary" + " value";
        i = i + 1;
    }
    print(item.label);
    return 0;
}
DR
compile "$tmp/auto.dr"
SVM_GC_TRACE=1 timeout 10 "$vm" "$tmp/test.b" >"$tmp/out" 2>"$tmp/trace"
grep -Fxq 'temporary value' "$tmp/out"
test "$(grep -c '^\[gc\].*freed=[1-9]' "$tmp/trace")" -gt 2
awk '/^\[gc\]/ {split($4, a, "="); if (a[2] > 8) exit 1}' "$tmp/trace"

echo 'int main(){ gc(1); }' > "$tmp/invalid.dr"
if ./build/compiler "$tmp/invalid.dr" "$tmp/test.s" 2>"$tmp/err"; then exit 1; fi
grep -Fq 'gc takes no arguments' "$tmp/err"
echo 'GC tests passed'
