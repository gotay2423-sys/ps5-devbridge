#include "../client/include/devbridge.h"
#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
#include <windows.h>
#define sleep_ms(x) Sleep(x)
#else
#include <unistd.h>
#define sleep_ms(x) usleep((x) * 1000)
#endif

/* Nested functions to demonstrate stack frame unwinding */
void trigger_null_pointer_dereference(void) {
    DEV_LOG_WARN("Physics", "Simulating physics collision on invalid actor address...");
    sleep_ms(200);

    /* Intentional fault: write to null pointer */
    volatile int *invalid_ptr = (volatile int *)0x0;
    *invalid_ptr = 0xDEADBEEF;
}

void process_actor_physics(int actor_id) {
    DEV_LOG_DEBUG("Physics", "Updating actor ID %d coordinates...", actor_id);
    trigger_null_pointer_dereference();
}

void game_subsystem_tick(void) {
    DEV_LOG_INFO("Engine", "Tick 104: All subsystems nominal.");
    process_actor_physics(42);
}

int main(int argc, char **argv) {
    const char *host_ip = "192.168.12.212";
    uint16_t port = 9100;

    if (argc > 1) {
        host_ip = argv[1];
    }

    printf("[Test App] Connecting to DevBridge at %s:%u...\n", host_ip, port);
    devbridge_notify_ps5("DevBridge Starting: %s:%u", host_ip, port);

    devbridge_config_t config = {
        .host_ip = host_ip,
        .host_port = port,
        .app_name = "crash_test_demo",
        .base_address = 0, /* Auto-detect */
        .install_signals = true
    };

    if (!devbridge_init(&config)) {
        fprintf(stderr, "[Test App] Failed to initialize DevBridge!\n");
        return 1;
    }

    /* Wait a moment for TCP connection handshake to establish */
    sleep_ms(500);

    DEV_LOG_INFO("Init", "PlayStation 5 DevBridge Client initialized successfully!");
    DEV_LOG_DEBUG("Memory", "Allocated 64MB VRAM pool for texture caches.");
    DEV_LOG_WARN("Display", "HDR tone-mapping not calibrated; falling back to BT.709.");

    sleep_ms(800);

    /* Run game tick that triggers the nested crash */
    game_subsystem_tick();

    devbridge_shutdown();
    return 0;
}
