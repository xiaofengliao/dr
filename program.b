entry_module 0

module "/data/code/c++/virtual_machine/simple_vm_repl/program.src" 1 0

import "counter" "/data/code/c++/virtual_machine/simple_vm_repl/math.src" "counter" G
import "bump_counter" "/data/code/c++/virtual_machine/simple_vm_repl/math.src" "bump_counter" F
import "hot_mul" "/data/code/c++/virtual_machine/simple_vm_repl/math.src" "hot_mul" F
import "mul_double" "/data/code/c++/virtual_machine/simple_vm_repl/math.src" "mul_double" F
import "read_counter" "/data/code/c++/virtual_machine/simple_vm_repl/metrics.src" "read_counter" F
import "bump_through_metrics" "/data/code/c++/virtual_machine/simple_vm_repl/metrics.src" "bump_through_metrics" F
import "native_add" "/data/code/c++/virtual_machine/simple_vm_repl/native_api.src" "native_add" N
import "native_strlen" "/data/code/c++/virtual_machine/simple_vm_repl/native_api.src" "native_strlen" N
import "native_greet" "/data/code/c++/virtual_machine/simple_vm_repl/native_api.src" "native_greet" N
import "native_scale" "/data/code/c++/virtual_machine/simple_vm_repl/native_api.src" "native_scale" N
import "on_fast_timer" "/data/code/c++/virtual_machine/simple_vm_repl/timers.src" "on_fast_timer" F
import "on_slow_timer" "/data/code/c++/virtual_machine/simple_vm_repl/timers.src" "on_slow_timer" F
import "cycle_sum" "/data/code/c++/virtual_machine/simple_vm_repl/cycle_a.src" "cycle_sum" F

function "main" I 0 7

PUSH_STRING "== heap / array =="
PRINT
PUSH 10
PUSH 20
PUSH 30
NEW_ARRAY 3
STORE 0
LOAD 0
STORE 1
LOAD 1
PUSH 1
PUSH 99
SET_INDEX
LOAD 0
PRINT
PUSH_STRING "Hello, "
PUSH_STRING "VM"
ADD
STORE 2
LOAD 2
PRINT
PUSH_DOUBLE 1.5
PUSH_DOUBLE 2.5
PUSH_DOUBLE 3.5
NEW_ARRAY 3
STORE 3
LOAD 3
PRINT
PUSH_STRING "== arithmetic =="
PRINT
PUSH 6
PUSH 7
MUL
PRINT
PUSH 7
PUSH 2
DIV
PRINT
PUSH_DOUBLE 7
PUSH 2
DIV
PRINT
PUSH_DOUBLE 2.5
PUSH 4
TO_DOUBLE
CALL_IMPORT 3
PRINT
PUSH 5
TO_DOUBLE
STORE 4
LOAD 4
PUSH_DOUBLE 2
DIV
PRINT
PUSH_STRING "== modules / live binding =="
PRINT
LOAD_IMPORT_GLOBAL 0
PRINT
CALL_IMPORT 1
PRINT
LOAD_IMPORT_GLOBAL 0
PRINT
CALL_IMPORT 4
PRINT
CALL_IMPORT 5
PRINT
LOAD_IMPORT_GLOBAL 0
PRINT
CALL_IMPORT 12
PRINT
PUSH_STRING "== if / else =="
PRINT
LOAD 0
PUSH 1
GET_INDEX
PUSH 50
GT
JMP_IF_FALSE 81
PUSH_STRING "large"
PRINT
JMP 83
PUSH_STRING "small"
PRINT
PUSH_STRING "== ffi =="
PRINT
PUSH 7
PUSH 8
CALL_IMPORT 6
PRINT
PUSH_STRING "foreign"
CALL_IMPORT 7
PRINT
PUSH_STRING "VM"
CALL_IMPORT 8
PRINT
PUSH_DOUBLE 3
PUSH_DOUBLE 2.5
CALL_IMPORT 9
PRINT
PUSH_STRING "== baseline jit =="
PRINT
PUSH 6
STORE 5
PUSH 1
STORE 6
LOAD 5
PUSH 0
GT
JMP_IF_FALSE 118
LOAD 6
PUSH 2
CALL_IMPORT 2
STORE 6
LOAD 5
PUSH 1
SUB
STORE 5
JMP 105
LOAD 6
PRINT
PUSH_STRING "== event loop =="
PRINT
PUSH_STRING "sync start"
PRINT
PUSH_IMPORT_FUNCTION 11
PUSH 20
SET_TIMEOUT
POP
PUSH_IMPORT_FUNCTION 10
PUSH 5
SET_TIMEOUT
POP
PUSH_STRING "sync end"
PRINT
PUSH 0
RETURN

end

function "__module_init__" I 0 0

PUSH 0
RETURN

end

end_module

module "/data/code/c++/virtual_machine/simple_vm_repl/math.src" 3 -1

global "counter" I

export "counter" G 0
export "bump_counter" F 0
export "hot_mul" F 1
export "mul_double" F 2

function "bump_counter" I 0 0

LOAD_GLOBAL 0
PUSH 1
ADD
STORE_GLOBAL 0
LOAD_GLOBAL 0
RETURN

end

function "hot_mul" I 2 2 I I

LOAD 0
LOAD 1
MUL
RETURN

end

function "mul_double" D 2 2 D D

LOAD 0
LOAD 1
MUL
RETURN

end

function "__module_init__" I 0 0

PUSH 1
STORE_GLOBAL 0
PUSH 0
RETURN

end

end_module

module "/data/code/c++/virtual_machine/simple_vm_repl/metrics.src" 2 -1

import "counter" "/data/code/c++/virtual_machine/simple_vm_repl/math.src" "counter" G
import "bump_counter" "/data/code/c++/virtual_machine/simple_vm_repl/math.src" "bump_counter" F

export "read_counter" F 0
export "bump_through_metrics" F 1

function "read_counter" I 0 0

LOAD_IMPORT_GLOBAL 0
RETURN

end

function "bump_through_metrics" I 0 0

CALL_IMPORT 1
RETURN

end

function "__module_init__" I 0 0

PUSH 0
RETURN

end

end_module

module "/data/code/c++/virtual_machine/simple_vm_repl/native_api.src" 0 -1

export "native_add" N 0
export "native_strlen" N 1
export "native_greet" N 2
export "native_scale" N 3

native "native_add" "./libnative_test.so" "native_add" I 2 I I

native "native_strlen" "./libnative_test.so" "native_strlen" I 1 S

native "native_greet" "./libnative_test.so" "native_greet" S 1 S

native "native_scale" "./libnative_test.so" "native_scale" D 2 D D

function "__module_init__" I 0 0

PUSH 0
RETURN

end

end_module

module "/data/code/c++/virtual_machine/simple_vm_repl/timers.src" 2 -1

export "on_fast_timer" F 0
export "on_slow_timer" F 1

function "on_fast_timer" I 0 0

PUSH_STRING "fast timer"
PRINT
PUSH 0
RETURN

end

function "on_slow_timer" I 0 0

PUSH_STRING "slow timer"
PRINT
PUSH 0
RETURN

end

function "__module_init__" I 0 0

PUSH 0
RETURN

end

end_module

module "/data/code/c++/virtual_machine/simple_vm_repl/cycle_a.src" 1 -1

global "a_value" I

import "b_value" "/data/code/c++/virtual_machine/simple_vm_repl/cycle_b.src" "b_value" G

export "a_value" G 0
export "cycle_sum" F 0

function "cycle_sum" I 0 0

LOAD_GLOBAL 0
LOAD_IMPORT_GLOBAL 0
ADD
RETURN

end

function "__module_init__" I 0 0

PUSH 10
STORE_GLOBAL 0
PUSH 0
RETURN

end

end_module

module "/data/code/c++/virtual_machine/simple_vm_repl/cycle_b.src" 1 -1

global "b_value" I

import "a_value" "/data/code/c++/virtual_machine/simple_vm_repl/cycle_a.src" "a_value" G

export "b_value" G 0
export "read_a_from_b" F 0

function "read_a_from_b" I 0 0

LOAD_IMPORT_GLOBAL 0
RETURN

end

function "__module_init__" I 0 0

PUSH 20
STORE_GLOBAL 0
PUSH 0
RETURN

end

end_module

