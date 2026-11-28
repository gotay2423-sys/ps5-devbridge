# CMake Toolchain File for PlayStation 5 (FreeBSD 12 x86-64 Target)
set(CMAKE_SYSTEM_NAME FreeBSD)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

# Set Clang as cross-compiler
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)

set(DEVBRIDGE_TARGET_TRIPLE "x86_64-unknown-freebsd12")

# Common compiler flags for PS5 payloads
set(CMAKE_C_FLAGS_INIT "-target ${DEVBRIDGE_TARGET_TRIPLE} -g -O2 -fno-omit-frame-pointer -fPIC -D__FreeBSD__ -DDEVBRIDGE_POSIX")
set(CMAKE_CXX_FLAGS_INIT "-target ${DEVBRIDGE_TARGET_TRIPLE} -g -O2 -fno-omit-frame-pointer -fPIC -D__FreeBSD__ -DDEVBRIDGE_POSIX")

# Linker flags (PIC executable / shared ELF)
set(CMAKE_EXE_LINKER_FLAGS_INIT "-target ${DEVBRIDGE_TARGET_TRIPLE} -fuse-ld=lld -pie")
