#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

compile() {
    ./build/compiler "$1" "$tmp/test.s" >/dev/null
    ./build/assembler "$tmp/test.s" "$tmp/test.b" >/dev/null
    test "$(head -c4 "$tmp/test.b")" = SVM9
}

check() {
    compile "$1"
    timeout 5 ./build/vm "$tmp/test.b" >"$tmp/out" 2>"$tmp/err" || {
        cat "$tmp/err" >&2
        exit 1
    }
    diff -u - "$tmp/out"
}

reject() {
    echo "$1" > "$tmp/invalid.dr"
    if ./build/compiler "$tmp/invalid.dr" "$tmp/test.s" >/dev/null 2>"$tmp/err"; then
        echo "unexpected compile success: $1" >&2
        exit 1
    fi
    grep -Fq "$2" "$tmp/err" || { cat "$tmp/err" >&2; exit 1; }
}

check examples/game_loop.dr <<'OUT'
player offline
Alice
9
Alice
10
OUT
test ! -s "$tmp/err"

cat > "$tmp/lib.dr" <<'DR'
export class Player {
    int hp;
    Player(int hp) { this.hp = hp; }
    int add(int n) { this.hp = this.hp + n; print(this.hp); return this.hp; }
}
export map<string, Player> online;
export Player[] team;
export int score(Player[] party) { return party[0].hp; }
export int fail() { throw "bad player"; }
export int report(Player p, double weight) { print(p.hp * weight); return 0; }
DR
cat > "$tmp/main.dr" <<'DR'
import * as api from "./lib.dr";
import { online, team, Player, score } from "./lib.dr";
class Room { Player[] party; map<int, Player> byId; }

int main() {
    Room a = new Room();
    Room b = new Room();
    a.party.push(new Player(12));
    a.byId[2] = a.party[0];
    print(b.party.length + b.byId.length);
    Player[] members = [a.byId[2]];
    team.push(members[0]);
    online["a" + "b"] = team[0];
    api.online["ab"].hp = 22;
    print(score(members));
    print(api.team.length);
    print(online.has("ab"));
    print(online.keys());
    print(online.remove("ab"));
    print(online.remove("ab"));
    print(team.pop().hp);
    try { print(api.team.pop()); } catch (string e) { print(e); }
    try { api.online["x"] = 1; } catch (Error e) { print(e.message); }
    print(online.length);
    map<int, string> names;
    names[5] = "first";
    names[5] = "second";
    names[1] = "hello";
    print(names.keys());
    print(names[5]);
    print(names.clear());
    try { print(names[1]); } catch (string e) { print(e); }

    int[] ids = [];
    int[] alias = ids;
    int i = 0;
    while (2000 > i) { ids.push(i); i = i + 1; }
    print(alias.remove(0));
    print(alias[0]);
    print(ids.pop());
    print(ids.clear());
    print(alias.length);
    double[] weights;
    weights.push(3);
    print(weights[0] / 2);
    try { print(ids[0]); } catch (Error e) { print(e.message); }
    return 0;
}
DR
check "$tmp/main.dr" <<'OUT'
0
22
1
1
[ab]
1
0
22
pop from empty array
type mismatch: expected Player
0
[1, 5]
second
2
map key not found: 1
0
1
1999
1998
0
1.5
array index out of range
OUT
test ! -s "$tmp/err"

cat > "$tmp/errors.dr" <<'DR'
import { fail } from "./lib.dr";
int descending(int n) {
    if (n > 0) { return descending(n - 1); }
    return fail();
}
int early() {
    try { return 7; } catch (string e) { return 0; }
}
int main() {
    string e = "outer";
    try {
        try { print(99 + descending(12)); }
        catch (Error e) { print(e.message); throw e; }
    } catch (string e) { print(e + " caught"); }
    print(e);
    print(early());
    try { print(4 / 0); } catch (string e) { print(e); }
    try { print(42); } catch (string e) { print("unreachable"); }
    try { throw "end"; } catch (string e) { print(e); }
    return 0;
}
DR
check "$tmp/errors.dr" <<'OUT'
bad player
bad player caught
outer
7
integer division by zero
42
end
OUT
test ! -s "$tmp/err"

cat > "$tmp/timers.dr" <<'DR'
import * as api from "./lib.dr";
import { Player, report } from "./lib.dr";
int doomed;
int shouldNotRun() { print("unexpected"); return 0; }
int cancelPending() { print(clearTimeout(doomed)); return 0; }
int bad() { throw "failed interval"; }
int good(string label, Player player) {
    print(label);
    print(player.hp);
    return 0;
}
int main() {
    Player p = new Player(1);
    int id = setInterval(shouldNotRun, 5000);
    print(clearInterval(id));
    print(clearInterval(id));
    try { setInterval(shouldNotRun, 0); } catch (string e) { print(e); }
    try { setTimeout(shouldNotRun, 0 - 1); } catch (string e) { print(e); }
    try { setTimeout(api.report, 0, 3, 2); } catch (string e) { print(e); }
    setTimeout(cancelPending, 0);
    doomed = setTimeout(shouldNotRun, 0);
    setTimeout(p.add, 0, 3);
    setTimeout(report, 0, p, 2);
    setTimeout(api.report, 0, p, 0.5);
    setInterval(bad, 1);
    setTimeout(good, 10, "still alive", p);
    p.hp = 7;
    return 0;
}
DR
check "$tmp/timers.dr" <<'OUT'
1
0
interval must be positive
setTimeout delay cannot be negative
type mismatch: expected Player
1
10
20
5
still alive
10
OUT
test "$(grep -c 'failed interval' "$tmp/err")" = 1

echo 'int main(){throw "unhandled";}' > "$tmp/unhandled.dr"
compile "$tmp/unhandled.dr"
if timeout 5 ./build/vm "$tmp/test.b" 2>"$tmp/err"; then exit 1; fi
grep -Fq 'unhandled' "$tmp/err"

reject 'int main(){int[] a; a.push("bad");}' 'argument type mismatch'
reject 'int main(){map<string, int> a; a[1] = 2;}' 'key type mismatch'
reject 'int main(){map<int, string> a; a[1] = 2;}' 'element type mismatch'
reject 'int main(){Missing[] a;}' 'unknown class'
reject 'int main(){map<int, Missing> a;}' 'unknown class'
reject 'int main(){throw 3;}' 'throw requires'
reject 'int main(){try {} catch(int e) {}}' 'catch requires'
reject 'int main(){try {} catch(string e) {} print(e);}' 'unknown variable'
reject 'int f(int a){return a;} int main(){setTimeout(f, 0);}' 'wrong argument count'
reject 'int f(int a){return a;} int main(){setInterval(f, 1, "bad");}' 'timer callback argument type mismatch'
reject 'import { Player } from "./lib.dr"; int main(){Player p; setTimeout(p.add, 0, "x");}' 'timer callback argument type mismatch'
echo "Game runtime tests passed"
