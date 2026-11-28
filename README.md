# PS5 DevBridge

**Remote Developer Bridge, Automated Deployment & Crash Diagnostics Suite for PlayStation 5 Homebrew**

`ps5-devbridge` provides a modern developer toolchain for the PlayStation 5 homebrew ecosystem:
* **One-Command Deploy & Run**: Deploy unstripped ELF binaries directly to your PS5 over your local network and immediately attach the live diagnostics listener in one step (`ps5-dev run`).
* **High-Throughput Non-Blocking Logging**: Stream structured, tagged logs (`DEV_LOG_INFO`, `DEV_LOG_WARN`, etc.) over a local TCP socket without locking the main thread or causing frame drops.
* **Symbolicated Crash Reports**: Intercepts unhandled CPU exceptions (`SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`), captures registers and stack backtraces, and translates them back to exact source code files and line numbers using `llvm-symbolizer`.
* **Zero Allocations During Crashes**: The emergency signal handler uses a fixed-memory wire protocol to ensure post-mortem telemetry sends even when the heap is completely corrupted.

---

## 1. Quickstart (PC Host)

### Prerequisites
* Python 3.10+
* LLVM (`clang`, `llvm-symbolizer`)

### Setup Host Tooling
```bash
cd host
python -m pip install -r requirements.txt
```

### Usage Modes

#### A. One-Command Deploy & Run (Deploy $\rightarrow$ Launch $\rightarrow$ Stream Logs)
```bash
# Deploys my_game.elf to PS5 ELF loader (port 9020) and attaches live log viewer
python ps5-dev.py run ./build/my_game.elf --ps5-ip 192.168.1.150
```

#### B. Listen-Only Mode (Attach to already running app)
```bash
python ps5-dev.py listen --elf ./build/my_game.elf
```

---

## 2. Integrating with your PS5 Homebrew App

### Step 1: Include and Initialize
Add `devbridge.h` and link `devbridge.c` (or `libdevbridge.a`) in your project:

```c
#include "devbridge.h"

int main(void) {
    devbridge_config_t config = {
        .host_ip = "192.168.1.100",  // IP address of your development PC
        .host_port = 9100,           // DevBridge host port (default: 9100)
        .app_name = "MyPS5App",
        .install_signals = true      // Catches SIGSEGV and sends symbolicated stack traces
    };

    if (!devbridge_init(&config)) {
        // Fallback or warning if host PC isn't listening
    }

    DEV_LOG_INFO("Core", "Subsystem initialized!");
    DEV_LOG_DEBUG("Renderer", "Initialized surface at 3840x2160.");
    
    // ... your game or application loop ...

    devbridge_shutdown();
    return 0;
}
```

### Step 2: Logging Macros
Use non-blocking logging macros anywhere in your code:
```c
DEV_LOG_DEBUG("Audio", "Decoded frame %d", frame_idx);
DEV_LOG_INFO("Engine", "Game loop started at 60 FPS");
DEV_LOG_WARN("Asset", "Texture '%s' not cached, reloading", path);
DEV_LOG_ERROR("Network", "Socket connection dropped: %d", err);
```

---

## 3. Building the Library (CMake)

### As a Subproject in your CMake build:
```cmake
add_subdirectory(ps5-devbridge)
target_link_libraries(my_ps5_app PRIVATE devbridge)
```

### Standalone Build:
```bash
mkdir build && cd build
cmake ..
cmake --build .
```

---

## 4. Crash Diagnostics Example

When an unhandled exception occurs (such as a null pointer dereference in physics calculation):

```
 🚨 CRASH DETECTED: SIGSEGV (Segmentation Fault / Invalid Address) 🚨 
Faulting Address: 0x0
Target App: crash_test_demo | ASLR Base: 0x7ff692550000

CPU Register State (x86-64)
RAX: 0x0          RBX: 0x180c87...  RCX: 0x0
RDX: 0x0          RSI: 0x0          RDI: 0x180c87...
RBP: 0x44f1affd70 RSP: 0x44f1affd40 RIP: 0x7ff692558249

Symbolicated Call Stack (Backtrace)
#   Address         Function                           Source Location
0   0x7ff692558249  trigger_null_pointer_dereference   examples/crash_test.c:20
1   0x7ff69255828b  process_actor_physics              examples/crash_test.c:26
2   0x7ff6925582cc  game_subsystem_tick                examples/crash_test.c:31
3   0x7ff6925583f1  main                               examples/crash_test.c:64
```

---

## License
MIT License. Free and open-source for all homebrew developers.
