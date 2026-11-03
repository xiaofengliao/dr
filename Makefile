CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
VM_LIBS = -lasmjit -lffi -luv -pthread -ldl

all: compiler assembler vm libnative_test.so

parser.tab.cpp parser.tab.h: parser.y ast.h
	bison --defines=parser.tab.h -o parser.tab.cpp parser.y

lexer.yy.cpp: lexer.l parser.tab.h
	flex -o lexer.yy.cpp lexer.l

compiler: compiler.cpp frontend.cpp frontend.h codegen.cpp codegen.h ast.h parser.tab.cpp lexer.yy.cpp
	$(CXX) $(CXXFLAGS) compiler.cpp frontend.cpp codegen.cpp parser.tab.cpp lexer.yy.cpp -o compiler

assembler: assembler.cpp
	$(CXX) $(CXXFLAGS) assembler.cpp -o assembler

vm: vm.cpp frontend.cpp frontend.h codegen.cpp codegen.h ast.h parser.tab.cpp lexer.yy.cpp
	$(CXX) $(CXXFLAGS) vm.cpp frontend.cpp codegen.cpp parser.tab.cpp lexer.yy.cpp -o vm $(VM_LIBS)

libnative_test.so: native_test.cpp
	$(CXX) $(CXXFLAGS) -fPIC -shared native_test.cpp -o libnative_test.so

run: all
	./compiler program.src program.s
	./assembler program.s program.b
	SVM_JIT_TRACE=1 ./vm program.b

repl: all
	./compiler program.src program.s
	./assembler program.s program.b
	SVM_JIT_TRACE=1 ./vm program.b --repl 9000

runtime-tests: assembler vm
	./assembler tests/core_runtime.s tests/core_runtime.b
	./vm tests/core_runtime.b
	./assembler tests/cycle_runtime.s tests/cycle_runtime.b
	./vm tests/cycle_runtime.b

clean:
	rm -f compiler assembler vm libnative_test.so parser.tab.cpp parser.tab.h lexer.yy.cpp program.s program.b tests/*.b
