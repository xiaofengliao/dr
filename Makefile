CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
CPPFLAGS += -Isrc/compiler -Ibuild/generated
VM_LIBS = -lasmjit -lffi -luv -pthread -ldl

COMMON_OBJECTS = build/frontend.o build/codegen.o build/parser.tab.o build/lexer.yy.o

.PHONY: tour tour-tests jit-tests gc-tests game-tests class-tests all compiler assembler vm libnative_test.so run repl runtime-tests clean
all: compiler assembler vm libnative_test.so

compiler: build/compiler
assembler: build/assembler
vm: build/vm
libnative_test.so: build/libnative_test.so

build build/generated:
	mkdir -p $@

build/generated/parser.tab.cpp build/generated/parser.tab.h &: src/compiler/parser.y | build/generated
	bison --defines=build/generated/parser.tab.h -o build/generated/parser.tab.cpp $<

build/generated/lexer.yy.cpp: src/compiler/lexer.l | build/generated
	flex -o $@ $<

build/lexer.yy.o: build/generated/parser.tab.h

build/%.o: build/generated/%.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

build/%.o: src/compiler/%.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

build/compiler: build/compiler.o $(COMMON_OBJECTS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ -o $@

build/assembler: src/assembler/assembler.cpp src/bytecode.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< -o $@

build/vm: src/vm/vm.cpp $(COMMON_OBJECTS) src/vm/jit.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< $(COMMON_OBJECTS) -o $@ $(VM_LIBS)

build/libnative_test.so: examples/native_test.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) -fPIC -shared $< -o $@

build/program.s: build/compiler $(wildcard examples/*.dr)
	$< examples/program.dr $@

build/program.b: build/assembler build/program.s
	$< build/program.s $@

run: all build/program.b
	SVM_JIT_TRACE=1 ./build/vm build/program.b

repl: all build/program.b
	SVM_JIT_TRACE=1 ./build/vm build/program.b --repl 9000

build/tour/main.s: build/compiler examples/tour/main.dr examples/tour/rules.dr
	mkdir -p build/tour
	$< examples/tour/main.dr $@

build/tour/main.b: build/assembler build/tour/main.s
	$< build/tour/main.s $@

tour: all build/tour/main.b
	SVM_JIT_TRACE=1 SVM_GC_TRACE=1 ./build/vm build/tour/main.b

tour-tests: all build/tour/main.b
	sh tests/tour.sh

jit-tests: compiler assembler vm
	sh tests/jit.sh

gc-tests: compiler assembler vm
	sh tests/gc.sh

game-tests: compiler assembler vm
	sh tests/game_runtime.sh

class-tests: compiler assembler vm
	sh tests/classes.sh

runtime-tests: assembler vm
	./build/assembler tests/core_runtime.s build/core_runtime.b
	./build/vm build/core_runtime.b
	./build/assembler tests/cycle_runtime.s build/cycle_runtime.b
	./build/vm build/cycle_runtime.b

clean:
	rm -rf build

-include $(wildcard build/*.d)
