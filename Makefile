CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -O2

.PHONY: test bench clean

test: build/test
	./build/test

bench: build/bench
	./build/bench

build/test: tests/test.cpp src/clob.cpp include/clob.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude -o $@ tests/test.cpp src/clob.cpp

build/bench: bench/bench.cpp src/clob.cpp include/clob.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude -o $@ bench/bench.cpp src/clob.cpp

clean:
	rm -rf build
