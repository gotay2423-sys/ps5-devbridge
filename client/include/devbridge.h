#ifndef DEVBRIDGE_H
#define DEVBRIDGE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DEVBRIDGE_MAGIC        0x42564544  /* "DEVB" in little-endian */
#define DEVBRIDGE_VERSION      1
#define DEVBRIDGE_DEFAULT_PORT 9100

#define DEVBRIDGE_MAX_FRAMES   32
#define DEVBRIDGE_MAX_TAG_LEN  16
#define DEVBRIDGE_MAX_LOG_MSG  512

/* Packet Types */
typedef enum {
    DEVBRIDGE_PKT_HELLO     = 0x01,
    DEVBRIDGE_PKT_LOG       = 0x02,
    DEVBRIDGE_PKT_CRASH     = 0x03,
    DEVBRIDGE_PKT_TELEMETRY = 0x04,
    DEVBRIDGE_PKT_HEARTBEAT = 0x05
} devbridge_pkt_type_t;

/* Log Severity Levels */
typedef enum {
    DEVBRIDGE_LOG_DEBUG = 0,
    DEVBRIDGE_LOG_INFO  = 1,
    DEVBRIDGE_LOG_WARN  = 2,
    DEVBRIDGE_LOG_ERROR = 3
} devbridge_log_level_t;

#pragma pack(push, 1)

/* Wire Protocol Header (8 Bytes) */
typedef struct {
    uint32_t magic;
    uint8_t  version;
    uint8_t  packet_type;
    uint16_t payload_len;
} devbridge_header_t;

/* Hello / Handshake Payload */
typedef struct {
    uint64_t base_address;
    uint32_t pid;
    char     app_name[32];
} devbridge_payload_hello_t;

/* Log Entry Payload */
typedef struct {
    uint64_t timestamp_ms;
    uint8_t  level;
    char     tag[DEVBRIDGE_MAX_TAG_LEN];
    char     message[DEVBRIDGE_MAX_LOG_MSG];
} devbridge_payload_log_t;

/* x86-64 Register State for Crash Reporting */
typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rdi, rsi, rbp, rbx, rdx, rcx, rax;
    uint64_t rip;
    uint64_t rsp;
    uint64_t rflags;
    uint64_t fault_addr; /* Faulting virtual address */
} devbridge_regs_x86_64_t;

/* Crash Report Payload */
typedef struct {
    int32_t  signal_number;
    int32_t  signal_code;
    uint64_t fault_address;
    devbridge_regs_x86_64_t regs;
    uint32_t frame_count;
    uint64_t backtrace[DEVBRIDGE_MAX_FRAMES];
} devbridge_payload_crash_t;

#pragma pack(pop)

/* Configuration struct for devbridge_init */
typedef struct {
    const char *host_ip;
    uint16_t    host_port;
    const char *app_name;
    uint64_t    base_address;    /* ELF ASLR base address; 0 to auto-detect if available */
    bool        install_signals; /* Install SIGSEGV/SIGBUS/SIGILL/SIGFPE crash handlers */
} devbridge_config_t;

/**
 * Initialize DevBridge: establishes background connection and installs crash handler.
 * Returns true on successful initialization.
 */
bool devbridge_init(const devbridge_config_t *config);

/**
 * Disconnects socket and cleans up background threads.
 */
void devbridge_shutdown(void);

/**
 * Display an on-screen toast notification on the PlayStation 5 TV screen.
 */
void devbridge_notify_ps5(const char *fmt, ...);

/**
 * Log a message to DevBridge. Non-blocking; writes to an internal ring-buffer.
 */
void devbridge_log(devbridge_log_level_t level, const char *tag, const char *fmt, ...);

/**
 * Explicitly trigger a test crash (null pointer dereference) for verification.
 */
void devbridge_trigger_test_crash(void);

/* Convenience Macros */
#define DEV_LOG_DEBUG(tag, ...) devbridge_log(DEVBRIDGE_LOG_DEBUG, tag, __VA_ARGS__)
#define DEV_LOG_INFO(tag, ...)  devbridge_log(DEVBRIDGE_LOG_INFO,  tag, __VA_ARGS__)
#define DEV_LOG_WARN(tag, ...)  devbridge_log(DEVBRIDGE_LOG_WARN,  tag, __VA_ARGS__)
#define DEV_LOG_ERROR(tag, ...) devbridge_log(DEVBRIDGE_LOG_ERROR, tag, __VA_ARGS__)

#ifdef __cplusplus
}
#endif

#endif /* DEVBRIDGE_H */
