#!/usr/bin/env bash
set -e

echo "[ps5-devbridge] Building client for PlayStation 5 (FreeBSD 12)..."

TRIPLE="x86_64-unknown-freebsd12"
CFLAGS="-target ${TRIPLE} -g -O2 -fno-omit-frame-pointer -fPIC -D__FreeBSD__ -DDEVBRIDGE_POSIX"

mkdir -p build-ps5
clang ${CFLAGS} -I../client/include -c ../client/src/devbridge.c -o build-ps5/devbridge.o
llvm-ar rcs build-ps5/libdevbridge.a build-ps5/devbridge.o

echo "[ps5-devbridge] Successfully built build-ps5/libdevbridge.a!"
