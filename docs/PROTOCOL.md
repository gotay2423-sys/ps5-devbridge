# ps5-devbridge: Wire Protocol Specification

Version: 1.0  
Status: Draft

`ps5-devbridge` connects a PlayStation 5 homebrew application (the **Client**) to a development PC (the **Host**) over a TCP socket connection (default port: `9100`).

## Design Principles
1. **Zero Allocations During Crashes**: The crash handler must never call `malloc` or complex string formatters to prevent deadlocks or secondary faults if heap corruption caused the crash.
2. **Crash-Safe Binary Framing**: Fixed binary headers and structured packets for crashes; clean framed packets for logs.
3. **Resilient Streaming**: Disconnected sockets or network pauses must never block or freeze the main homebrew application.

---

## 1. Packet Structure

All multi-byte integers are serialized in **Little-Endian** format (native x86-64).

### Header (8 Bytes)
```
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|                          Magic ('DEVB')                       |
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|    Version    |  Packet Type  |          Payload Length       |
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
```

* `Magic` (4 bytes): `0x42564544` (ASCII `"DEVB"` in little-endian).
* `Version` (1 byte): `0x01`.
* `Packet Type` (1 byte):
  * `0x01`: `PKT_HELLO` (Handshake & ASLR base address)
  * `0x02`: `PKT_LOG` (Structured log entry)
  * `0x03`: `PKT_CRASH` (Signal crash dump with CPU context)
  * `0x04`: `PKT_TELEMETRY` (Memory, FPS, thread stats)
  * `0x05`: `PKT_HEARTBEAT` (Keepalive probe)
* `Payload Length` (2 bytes, `uint16_t`): Length of the packet payload following this header (max 65535 bytes).

---

## 2. Packet Definitions

### 2.1 `PKT_HELLO` (Type 0x01)
Sent immediately upon client connection.
```c
struct devbridge_pkt_hello {
    uint64_t base_address;     // ASLR load base of the main ELF
    uint32_t pid;              // Process ID
    char     app_name[32];     // Null-terminated application name
};
```

### 2.2 `PKT_LOG` (Type 0x02)
Sent when the client logs a message via `DEV_LOG_*`.
```c
enum devbridge_log_level {
    DEV_LOG_DEBUG = 0,
    DEV_LOG_INFO  = 1,
    DEV_LOG_WARN  = 2,
    DEV_LOG_ERROR = 3
};

struct devbridge_pkt_log {
    uint64_t timestamp_ms;     // Monotonic millisecond timestamp
    uint8_t  level;            // devbridge_log_level
    char     tag[15];          // Null-terminated tag (e.g. "Renderer", "Audio")
    char     message[];        // Variable length string (up to Payload Length - 24)
};
```

### 2.3 `PKT_CRASH` (Type 0x03)
Sent when `SIGSEGV`, `SIGBUS`, `SIGILL`, or `SIGFPE` occurs. Contains the raw CPU context and stack frame pointers for symbolication.

```c
struct devbridge_registers_x86_64 {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rdi, rsi, rbp, rbx, rdx, rcx, rax;
    uint64_t rip;
    uint64_t rsp;
    uint64_t rflags;
    uint64_t cr2;              // Faulting address (page fault address)
};

#define DEVBRIDGE_MAX_FRAMES 32

struct devbridge_pkt_crash {
    int32_t  signal_number;    // e.g., SIGSEGV (11), SIGBUS (10)
    int32_t  signal_code;      // si_code (SEGV_MAPERR, SEGV_ACCERR, etc.)
    uint64_t fault_address;    // si_addr (address that caused fault)
    struct devbridge_registers_x86_64 regs;
    uint32_t frame_count;      // Number of frames recorded
    uint64_t backtrace[DEVBRIDGE_MAX_FRAMES]; // Array of return addresses
};
```

### 2.4 `PKT_HEARTBEAT` (Type 0x05)
Zero-byte payload used to verify link liveness.
