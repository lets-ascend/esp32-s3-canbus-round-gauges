/**
 * @file main.cpp
 * @brief Unified entry point for MAYO-12POD-HMI:
 *        - [env:macos_sim]  Native Apple Silicon SDL2 + LVGL 8.4 12-Pod Simulator
 *        - [env:dfr1221_s3] ESP32-S3R8 (Core 0 TWAI 1 Mbps CAN + Core 1 LVGL 8.4 PSRAM)
 */

#include "mayo_hal.h"

#ifdef MAYO_TARGET_ESP32S3
#include <Arduino.h>

void setup() {
    Serial.begin(115200);
    mayo_hal_init();
}

void loop() {
    mayo_hal_step();
}

#else // MAYO_TARGET_MACOS_SIM

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    if (!mayo_hal_init()) {
        return 1;
    }

    while (mayo_hal_step()) {
        // 60 FPS SDL2 + 50 Hz CAN physics loop driven inside mayo_hal_step()
    }

    return 0;
}

#endif
