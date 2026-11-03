entry_module 0

module "/main" 1 0
import "counter" "/math" "counter" G
import "bump" "/math" "bump" F
import "muld" "/math" "muld" F
function "main" I 0 0
LOAD_IMPORT_GLOBAL 0
PRINT
CALL_IMPORT 1
PRINT
LOAD_IMPORT_GLOBAL 0
PRINT
PUSH_DOUBLE 2.5
PUSH 4
TO_DOUBLE
CALL_IMPORT 2
PRINT
PUSH 7
PUSH 2
DIV
PRINT
PUSH_DOUBLE 7
PUSH 2
DIV
PRINT
PUSH 0
RETURN
end
function "__module_init__" I 0 0
PUSH 0
RETURN
end
end_module

module "/math" 2 -1
global "counter" I
export "counter" G 0
export "bump" F 0
export "muld" F 1
function "bump" I 0 0
LOAD_GLOBAL 0
PUSH 1
ADD
STORE_GLOBAL 0
LOAD_GLOBAL 0
RETURN
end
function "muld" D 2 2 D D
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
