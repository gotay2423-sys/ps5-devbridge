@echo off
setlocal

echo [ps5-devbridge] Building client for PlayStation 5 (FreeBSD 12)...

if not defined PS5_PAYLOAD_SDK (
    echo Note: PS5_PAYLOAD_SDK is not set. Using standalone Clang target...
)

REM Build static library
clang -target x86_64-unknown-freebsd12 -g -O2 -fno-omit-frame-pointer -fPIC -D__FreeBSD__ -DDEVBRIDGE_POSIX -I../client/include -c ../client/src/devbridge.c -o ../client/libdevbridge.o
if %ERRORLEVEL% EQU 0 (
    llvm-ar rcs ../client/libdevbridge.a ../client/libdevbridge.o
    echo [ps5-devbridge] Successfully built ../client/libdevbridge.a!
) else (
    echo [ps5-devbridge] Error building libdevbridge. Ensure FreeBSD sysroot headers are installed or use PS5 SDK.
)

endlocal
