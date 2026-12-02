CXX ?= g++
CXXFLAGS ?= -std=c++14 -Wall -Wextra -O2
.PHONY: all clean
all: vmtrace
vmtrace: main.cpp
	$(CXX) $(CXXFLAGS) -o $@ $<
short-loop: short-loop.asm
	nasm -f elf64 $< -o short-loop.o
	ld short-loop.o -o $@
clean:
	rm -f vmtrace short-loop short-loop.o
