#define _GNU_SOURCE
#include "../include/devbridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>

#if defined(__unix__) || defined(__FreeBSD__) || defined(__APPLE__) || defined(__linux__)
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <ucontext.h>
#define DEVBRIDGE_POSIX 1
#elif defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#define DEVBRIDGE_WINDOWS 1
#endif

/* Ring buffer configuration */
#define RING_BUFFER_SIZE 128

typedef struct {
    devbridge_payload_log_t items[RING_BUFFER_SIZE];
    volatile size_t head;
    volatile size_t tail;
} devbridge_ring_buffer_t;

/* Global state */
static devbridge_config_t g_config;
static volatile bool g_running = false;
static int g_socket_fd = -1;
static devbridge_ring_buffer_t g_log_ring;

#if defined(DEVBRIDGE_POSIX)
static pthread_t g_worker_thread;
static pthread_mutex_t g_ring_mutex = PTHREAD_MUTEX_INITIALIZER;
static struct sigaction g_old_sigsegv, g_old_sigbus, g_old_sigill, g_old_sigfpe;
#elif defined(DEVBRIDGE_WINDOWS)
static HANDLE g_worker_thread = NULL;
static CRITICAL_SECTION g_ring_lock;
#endif

/* Forward declarations */
static uint64_t devbridge_get_time_ms(void);
static void devbridge_emergency_send_crash(const devbridge_payload_crash_t *crash);

#if defined(DEVBRIDGE_POSIX)
static void devbridge_signal_handler(int sig, siginfo_t *info, void *ucontext);
#elif defined(DEVBRIDGE_WINDOWS)
static LONG WINAPI devbridge_windows_vectored_handler(PEXCEPTION_POINTERS pExceptionInfo);
#endif

/* Auto-detect base address if 0 */
static uint64_t devbridge_detect_base_address(void) {
    if (g_config.base_address != 0) {
        return g_config.base_address;
    }
#if defined(DEVBRIDGE_WINDOWS)
    return (uint64_t)(uintptr_t)GetModuleHandleA(NULL);
#elif defined(DEVBRIDGE_POSIX)
    return 0;
#else
    return 0;
#endif
}

static uint64_t devbridge_get_time_ms(void) {
#if defined(DEVBRIDGE_POSIX)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ((uint64_t)ts.tv_sec * 1000ULL) + ((uint64_t)ts.tv_nsec / 1000000ULL);
#elif defined(DEVBRIDGE_WINDOWS)
    return (uint64_t)GetTickCount64();
#else
    return 0;
#endif
}

static int devbridge_connect_socket(const char *ip, uint16_t port) {
#if defined(DEVBRIDGE_WINDOWS)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    int sock = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        return -1;
    }

    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip, &serv_addr.sin_addr) <= 0) {
#if defined(DEVBRIDGE_POSIX)
        close(sock);
#elif defined(DEVBRIDGE_WINDOWS)
        closesocket(sock);
#endif
        return -1;
    }

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
#if defined(DEVBRIDGE_POSIX)
        close(sock);
#elif defined(DEVBRIDGE_WINDOWS)
        closesocket(sock);
#endif
        return -1;
    }

    return sock;
}

/* Background worker: sends handshake, then flushes queued logs */
#if defined(DEVBRIDGE_POSIX)
static void *devbridge_worker_loop(void *arg)
#elif defined(DEVBRIDGE_WINDOWS)
static DWORD WINAPI devbridge_worker_loop(LPVOID arg)
#endif
{
    (void)arg;

    while (g_running) {
        if (g_socket_fd < 0) {
            g_socket_fd = devbridge_connect_socket(g_config.host_ip, g_config.host_port);
            if (g_socket_fd >= 0) {
                /* Send PKT_HELLO */
                devbridge_header_t hdr;
                hdr.magic = DEVBRIDGE_MAGIC;
                hdr.version = DEVBRIDGE_VERSION;
                hdr.packet_type = DEVBRIDGE_PKT_HELLO;
                hdr.payload_len = sizeof(devbridge_payload_hello_t);

                devbridge_payload_hello_t hello;
                memset(&hello, 0, sizeof(hello));
                hello.base_address = devbridge_detect_base_address();
#if defined(DEVBRIDGE_POSIX)
                hello.pid = (uint32_t)getpid();
#elif defined(DEVBRIDGE_WINDOWS)
                hello.pid = (uint32_t)GetCurrentProcessId();
#endif
                if (g_config.app_name) {
                    strncpy(hello.app_name, g_config.app_name, sizeof(hello.app_name) - 1);
                }

                send(g_socket_fd, (const char *)&hdr, sizeof(hdr), 0);
                send(g_socket_fd, (const char *)&hello, sizeof(hello), 0);
            } else {
#if defined(DEVBRIDGE_POSIX)
                sleep(1);
#elif defined(DEVBRIDGE_WINDOWS)
                Sleep(1000);
#endif
                continue;
            }
        }

        /* Check ring buffer for queued log messages */
        bool has_item = false;
        devbridge_payload_log_t log_item;

#if defined(DEVBRIDGE_POSIX)
        pthread_mutex_lock(&g_ring_mutex);
#elif defined(DEVBRIDGE_WINDOWS)
        EnterCriticalSection(&g_ring_lock);
#endif

        if (g_log_ring.tail != g_log_ring.head) {
            log_item = g_log_ring.items[g_log_ring.tail];
            g_log_ring.tail = (g_log_ring.tail + 1) % RING_BUFFER_SIZE;
            has_item = true;
        }

#if defined(DEVBRIDGE_POSIX)
        pthread_mutex_unlock(&g_ring_mutex);
#elif defined(DEVBRIDGE_WINDOWS)
        LeaveCriticalSection(&g_ring_lock);
#endif

        if (has_item) {
            devbridge_header_t hdr;
            hdr.magic = DEVBRIDGE_MAGIC;
            hdr.version = DEVBRIDGE_VERSION;
            hdr.packet_type = DEVBRIDGE_PKT_LOG;
            hdr.payload_len = sizeof(devbridge_payload_log_t);

            if (send(g_socket_fd, (const char *)&hdr, sizeof(hdr), 0) < 0 ||
                send(g_socket_fd, (const char *)&log_item, sizeof(log_item), 0) < 0) {
#if defined(DEVBRIDGE_POSIX)
                close(g_socket_fd);
#elif defined(DEVBRIDGE_WINDOWS)
                closesocket(g_socket_fd);
#endif
                g_socket_fd = -1;
            }
        } else {
#if defined(DEVBRIDGE_POSIX)
            usleep(10000); /* 10ms */
#elif defined(DEVBRIDGE_WINDOWS)
            Sleep(10);
#endif
        }
    }

    return 0;
}

bool devbridge_init(const devbridge_config_t *config) {
    if (!config || !config->host_ip) return false;
    g_config = *config;
    g_running = true;
    g_log_ring.head = 0;
    g_log_ring.tail = 0;

#if defined(DEVBRIDGE_POSIX)
    pthread_mutex_init(&g_ring_mutex, NULL);
    if (config->install_signals) {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = devbridge_signal_handler;
        sa.sa_flags = SA_SIGINFO | SA_NODEFER | SA_RESETHAND;
        sigaction(SIGSEGV, &sa, &g_old_sigsegv);
        sigaction(SIGBUS,  &sa, &g_old_sigbus);
        sigaction(SIGILL,  &sa, &g_old_sigill);
        sigaction(SIGFPE,  &sa, &g_old_sigfpe);
    }
    pthread_create(&g_worker_thread, NULL, devbridge_worker_loop, NULL);
#elif defined(DEVBRIDGE_WINDOWS)
    InitializeCriticalSection(&g_ring_lock);
    if (config->install_signals) {
        AddVectoredExceptionHandler(1, devbridge_windows_vectored_handler);
    }
    g_worker_thread = CreateThread(NULL, 0, devbridge_worker_loop, NULL, 0, NULL);
#endif

    return true;
}

void devbridge_shutdown(void) {
    g_running = false;
    if (g_socket_fd >= 0) {
#if defined(DEVBRIDGE_POSIX)
        close(g_socket_fd);
#elif defined(DEVBRIDGE_WINDOWS)
        closesocket(g_socket_fd);
#endif
        g_socket_fd = -1;
    }
}

void devbridge_log(devbridge_log_level_t level, const char *tag, const char *fmt, ...) {
    devbridge_payload_log_t item;
    memset(&item, 0, sizeof(item));
    item.timestamp_ms = devbridge_get_time_ms();
    item.level = (uint8_t)level;

    if (tag) {
        strncpy(item.tag, tag, sizeof(item.tag) - 1);
    }

    va_list args;
    va_start(args, fmt);
    vsnprintf(item.message, sizeof(item.message) - 1, fmt, args);
    va_end(args);

#if defined(DEVBRIDGE_POSIX)
    pthread_mutex_lock(&g_ring_mutex);
#elif defined(DEVBRIDGE_WINDOWS)
    EnterCriticalSection(&g_ring_lock);
#endif

    size_t next_head = (g_log_ring.head + 1) % RING_BUFFER_SIZE;
    if (next_head != g_log_ring.tail) {
        g_log_ring.items[g_log_ring.head] = item;
        g_log_ring.head = next_head;
    }

#if defined(DEVBRIDGE_POSIX)
    pthread_mutex_unlock(&g_ring_mutex);
#elif defined(DEVBRIDGE_WINDOWS)
    LeaveCriticalSection(&g_ring_lock);
#endif
}

/* Emergency synchronous transmission on crash */
static void devbridge_emergency_send_crash(const devbridge_payload_crash_t *crash) {
    devbridge_header_t hdr;
    hdr.magic = DEVBRIDGE_MAGIC;
    hdr.version = DEVBRIDGE_VERSION;
    hdr.packet_type = DEVBRIDGE_PKT_CRASH;
    hdr.payload_len = sizeof(devbridge_payload_crash_t);

    /* If existing socket is open, attempt to write directly */
    if (g_socket_fd >= 0) {
        send(g_socket_fd, (const char *)&hdr, sizeof(hdr), 0);
        send(g_socket_fd, (const char *)crash, sizeof(*crash), 0);
    } else {
        /* Open fresh emergency socket if disconnected */
        int em_sock = devbridge_connect_socket(g_config.host_ip, g_config.host_port);
        if (em_sock >= 0) {
            send(em_sock, (const char *)&hdr, sizeof(hdr), 0);
            send(em_sock, (const char *)crash, sizeof(*crash), 0);
#if defined(DEVBRIDGE_POSIX)
            close(em_sock);
#elif defined(DEVBRIDGE_WINDOWS)
            closesocket(em_sock);
#endif
        }
    }
}

#if defined(DEVBRIDGE_POSIX)
static void devbridge_signal_handler(int sig, siginfo_t *info, void *ucontext) {
    ucontext_t *uc = (ucontext_t *)ucontext;
    devbridge_payload_crash_t crash;
    memset(&crash, 0, sizeof(crash));

    crash.signal_number = sig;
    if (info) {
        crash.signal_code = info->si_code;
        crash.fault_address = (uint64_t)(uintptr_t)info->si_addr;
    }

#if defined(__FreeBSD__) && defined(__x86_64__)
    /* FreeBSD x86_64 mcontext */
    mcontext_t *mc = &uc->uc_mcontext;
    crash.regs.rip = mc->mc_rip;
    crash.regs.rsp = mc->mc_rsp;
    crash.regs.rbp = mc->mc_rbp;
    crash.regs.rax = mc->mc_rax;
    crash.regs.rbx = mc->mc_rbx;
    crash.regs.rcx = mc->mc_rcx;
    crash.regs.rdx = mc->mc_rdx;
    crash.regs.rsi = mc->mc_rsi;
    crash.regs.rdi = mc->mc_rdi;
    crash.regs.r8  = mc->mc_r8;
    crash.regs.r9  = mc->mc_r9;
    crash.regs.r10 = mc->mc_r10;
    crash.regs.r11 = mc->mc_r11;
    crash.regs.r12 = mc->mc_r12;
    crash.regs.r13 = mc->mc_r13;
    crash.regs.r14 = mc->mc_r14;
    crash.regs.r15 = mc->mc_r15;
    crash.regs.rflags = mc->mc_rflags;
    crash.regs.fault_addr = crash.fault_address;
#elif defined(__linux__) && defined(__x86_64__)
    /* Linux x86_64 mcontext */
    greg_t *gregs = uc->uc_mcontext.gregs;
    crash.regs.rip = gregs[REG_RIP];
    crash.regs.rsp = gregs[REG_RSP];
    crash.regs.rbp = gregs[REG_RBP];
    crash.regs.rax = gregs[REG_RAX];
    crash.regs.rbx = gregs[REG_RBX];
    crash.regs.rcx = gregs[REG_RCX];
    crash.regs.rdx = gregs[REG_RDX];
    crash.regs.rsi = gregs[REG_RSI];
    crash.regs.rdi = gregs[REG_RDI];
    crash.regs.r8  = gregs[REG_R8];
    crash.regs.r9  = gregs[REG_R9];
    crash.regs.r10 = gregs[REG_R10];
    crash.regs.r11 = gregs[REG_R11];
    crash.regs.r12 = gregs[REG_R12];
    crash.regs.r13 = gregs[REG_R13];
    crash.regs.r14 = gregs[REG_R14];
    crash.regs.r15 = gregs[REG_R15];
    crash.regs.rflags = gregs[REG_EFL];
    crash.regs.fault_addr = crash.fault_address;
#endif

    /* Stack unwinding using Frame Pointers (RBP walk) */
    uint32_t count = 0;
    if (crash.regs.rip != 0) {
        crash.backtrace[count++] = crash.regs.rip;
    }

    void **frame = (void **)crash.regs.rbp;
    while (frame && count < DEVBRIDGE_MAX_FRAMES) {
        /* Check basic pointer sanity */
        if ((uintptr_t)frame < 0x1000 || (uintptr_t)frame > 0x7fffffffffffULL) {
            break;
        }
        void *return_addr = frame[1];
        if (!return_addr) break;

        crash.backtrace[count++] = (uint64_t)(uintptr_t)return_addr;
        frame = (void **)frame[0]; /* Next RBP */
    }
    crash.frame_count = count;

    devbridge_emergency_send_crash(&crash);
}
#elif defined(DEVBRIDGE_WINDOWS)
static LONG WINAPI devbridge_windows_vectored_handler(PEXCEPTION_POINTERS pInfo) {
    if (pInfo->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
        pInfo->ExceptionRecord->ExceptionCode == EXCEPTION_ILLEGAL_INSTRUCTION) {
        
        devbridge_payload_crash_t crash;
        memset(&crash, 0, sizeof(crash));

        crash.signal_number = 11; /* Emulate SIGSEGV */
        crash.fault_address = (uint64_t)pInfo->ExceptionRecord->ExceptionInformation[1];
        
        PCONTEXT ctx = pInfo->ContextRecord;
        crash.regs.rip = ctx->Rip;
        crash.regs.rsp = ctx->Rsp;
        crash.regs.rbp = ctx->Rbp;
        crash.regs.rax = ctx->Rax;
        crash.regs.rbx = ctx->Rbx;
        crash.regs.rcx = ctx->Rcx;
        crash.regs.rdx = ctx->Rdx;
        crash.regs.rsi = ctx->Rsi;
        crash.regs.rdi = ctx->Rdi;
        crash.regs.r8  = ctx->R8;
        crash.regs.r9  = ctx->R9;
        crash.regs.r10 = ctx->R10;
        crash.regs.r11 = ctx->R11;
        crash.regs.r12 = ctx->R12;
        crash.regs.r13 = ctx->R13;
        crash.regs.r14 = ctx->R14;
        crash.regs.r15 = ctx->R15;
        crash.regs.fault_addr = crash.fault_address;

        uint32_t count = 0;
        crash.backtrace[count++] = ctx->Rip;
        void **frame = (void **)ctx->Rbp;
        while (frame && count < DEVBRIDGE_MAX_FRAMES) {
            if ((uintptr_t)frame < 0x1000) break;
            void *ret = frame[1];
            if (!ret) break;
            crash.backtrace[count++] = (uint64_t)(uintptr_t)ret;
            frame = (void **)frame[0];
        }
        crash.frame_count = count;

        devbridge_emergency_send_crash(&crash);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

void devbridge_notify_ps5(const char *fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf) - 1, fmt, args);
    va_end(args);

#if defined(DEVBRIDGE_POSIX)
    /* Write to /dev/klog for serial/klog monitors */
    int kfd = open("/dev/klog", O_WRONLY);
    if (kfd >= 0) {
        write(kfd, "[DevBridge] ", 12);
        write(kfd, buf, strlen(buf));
        write(kfd, "\n", 1);
        close(kfd);
    }

    /* PS5 userspace notification syscall (Syscall 618 on Prospero/FreeBSD) */
    syscall(618, 0, buf, strlen(buf), 0);
#endif
}

void devbridge_trigger_test_crash(void) {
    volatile int *null_ptr = (volatile int *)NULL;
    *null_ptr = 42;
}
