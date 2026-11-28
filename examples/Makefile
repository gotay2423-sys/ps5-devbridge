# Makefile for ps5-devbridge client & examples

CC ?= clang
CFLAGS = -Wall -Wextra -g -O0 -fno-omit-frame-pointer -I../client/include
SRC = ../client/src/devbridge.c crash_test.c

# Native Windows build (for local testing without physical PS5)
native:
	gcc $(CFLAGS) $(SRC) -lws2_32 -o crash_test.exe

# Target PlayStation 5 / FreeBSD 12
ps5:
	clang -target x86_64-unknown-freebsd12 $(CFLAGS) $(SRC) -lpthread -o crash_test.elf

clean:
	rm -f crash_test.exe crash_test.elf *.o
