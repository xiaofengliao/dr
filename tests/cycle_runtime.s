entry_module 0

module "/main" 1 0
import "cycle_sum" "/a" "cycle_sum" F
function "main" I 0 0
CALL_IMPORT 0
PRINT
PUSH 0
RETURN
end
function "__module_init__" I 0 0
PUSH 0
RETURN
end
end_module

module "/a" 1 -1
global "a_value" I
import "b_value" "/b" "b_value" G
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

module "/b" 0 -1
global "b_value" I
import "a_value" "/a" "a_value" G
export "b_value" G 0
function "__module_init__" I 0 0
PUSH 20
STORE_GLOBAL 0
PUSH 0
RETURN
end
end_module
