#pragma once

#include <stdint.h>

// ============================================================================
// Hardware & Pinout Configuration (ESP32 + OLED 0.96" I2C + GY-87)
// ============================================================================

namespace cfg {

constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;
constexpr uint8_t PIN_BUTTON  = 0;        // Onboard BOOT button on ESP32 DevKit
constexpr uint32_t I2C_CLOCK_HZ = 400000; // Reduce to 100000 if using long jumper wires

// Display options
// Set OLED_DRIVER_SH1106 to 1 if your 0.96"/1.3" OLED shows a 2-pixel shifted edge or garbled columns.
#ifndef OLED_DRIVER_SH1106
#define OLED_DRIVER_SH1106 0
#endif

#ifndef OLED_FLIP_180
#define OLED_FLIP_180 0
#endif

constexpr uint8_t OLED_CONTRAST = 0xCF;

// GY-87 axis orientation options (adjust if you mount the sensor rotated/upside-down)
#ifndef GY87_SWAP_PITCH_ROLL
#define GY87_SWAP_PITCH_ROLL 0
#endif

#ifndef GY87_INVERT_PITCH
#define GY87_INVERT_PITCH 0
#endif

#ifndef GY87_INVERT_ROLL
#define GY87_INVERT_ROLL 0
#endif

#ifndef GY87_INVERT_YAW
#define GY87_INVERT_YAW 0
#endif

// Optional CSV telemetry over Serial (1 = enabled, 0 = off)
#ifndef ENABLE_SERIAL_TELEMETRY
#define ENABLE_SERIAL_TELEMETRY 0
#endif

// Display geometry
constexpr int SCREEN_W  = 128;
constexpr int SCREEN_H  = 64;
constexpr int HUD_TOP_H = 11;

// Button timings (ms)
constexpr uint32_t BTN_DEBOUNCE_MS   = 35;
constexpr uint32_t BTN_LONG_PRESS_MS = 1500;

// Flight physics constants
constexpr float CRUISE_SPEED_MPS  = 52.0f;  // ~101 kt
constexpr float MIN_SPEED_MPS     = 22.0f;  // ~43 kt
constexpr float MAX_SPEED_MPS     = 115.0f; // ~223 kt
constexpr float STALL_SPEED_MPS   = 33.5f;  // ~65 kt
constexpr float MAX_CTRL_PITCH_DEG = 65.0f;
constexpr float MAX_CTRL_ROLL_DEG  = 80.0f;
constexpr float K_TURN_RATE       = 0.85f;  // Coordinated turn yaw rate (rad/s at sin(roll)=1)
constexpr float K_RUDDER_RATE     = 0.55f;  // Additional yaw rate from sensor yaw/manual rudder
constexpr float MIN_ALTITUDE_M    = 3.0f;
constexpr float LOW_ALT_WARN_M    = 15.0f;

} // namespace cfg
