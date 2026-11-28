#include <Arduino.h>
#include <Wire.h>

#include "config.h"
#include "math3d.h"
#include "gfx_fb.h"
#include "oled_driver.h"
#include "gy87_driver.h"
#include "flight_sim.h"

// ============================================================================
// ESP32 3D Flight Simulator (OLED 0.96" I2C + GY-87 10-DOF IMU)
// ============================================================================

static GfxFramebuffer fb;
static OledDisplay    oled;
static Gy87Sensor     gy87;
static FlightSimulator sim;

static uint32_t lastMicros = 0;
static uint32_t lastTelemetryMs = 0;

// Button debounce & long-press state (ESP32 BOOT button on GPIO 0)
static bool     btnRawPrev     = true;
static bool     btnStable      = true;
static uint32_t btnDebounceMs  = 0;
static uint32_t btnPressStartMs = 0;
static bool     btnLongHandled = false;

// Optional Serial manual control fallback (when sensor is absent or testing)
static bool     manualOverride = false;
static float    manualPitchDeg = 0.0f;
static float    manualRollDeg  = 0.0f;
static float    throttleTrim   = 0.0f;

static void drawBootScreen(const char* line1, const char* line2, int progressPct) {
    fb.clear(false);
    fb.resetClipRect();
    fb.drawRect(0, 0, cfg::SCREEN_W, cfg::SCREEN_H, true);
    fb.drawText(14, 7, "ESP32 FLIGHT", 2, true);
    fb.drawHLine(6, 21, 116, true);
    fb.drawText(8, 27, line1, 1, true);
    fb.drawText(8, 37, line2, 1, true);

    if (progressPct >= 0) {
        fb.drawRect(8, 49, 112, 8, true);
        int fillW = (108 * progressPct) / 100;
        if (fillW > 0) fb.fillRect(10, 51, fillW, 4, true);
    }
    oled.flush(fb);
}

static void handleSerialCommands() {
    while (Serial.available() > 0) {
        const char ch = static_cast<char>(Serial.read());
        switch (ch) {
            case 'm':
            case 'M':
                sim.cycleCameraMode();
                Serial.print("Camera mode: ");
                Serial.println(static_cast<int>(sim.cameraMode()));
                break;
            case 'c':
            case 'C':
                if (gy87.state().mpuOk) {
                    drawBootScreen("RECALIBRANDO...", "MANTENHA PARADO", 50);
                    gy87.calibrate(100);
                    sim.triggerTareBanner();
                    Serial.println("GY-87 recalibrated.");
                }
                break;
            case 't':
            case 'T':
                gy87.tare();
                sim.triggerTareBanner();
                Serial.println("GY-87 level tared.");
                break;
            case 'r':
            case 'R':
                sim.reset();
                manualPitchDeg = 0.0f;
                manualRollDeg = 0.0f;
                throttleTrim = 0.0f;
                Serial.println("Simulator reset.");
                break;
            case '+':
            case '=':
                throttleTrim = m3d::clampf(throttleTrim + 0.25f, -1.0f, 1.0f);
                break;
            case '-':
            case '_':
                throttleTrim = m3d::clampf(throttleTrim - 0.25f, -1.0f, 1.0f);
                break;
            case 'w':
            case 'W':
                manualOverride = true;
                manualPitchDeg = m3d::clampf(manualPitchDeg + 5.0f, -45.0f, 45.0f);
                break;
            case 's':
            case 'S':
                manualOverride = true;
                manualPitchDeg = m3d::clampf(manualPitchDeg - 5.0f, -45.0f, 45.0f);
                break;
            case 'a':
            case 'A':
                manualOverride = true;
                manualRollDeg = m3d::clampf(manualRollDeg - 6.0f, -60.0f, 60.0f);
                break;
            case 'd':
            case 'D':
                manualOverride = true;
                manualRollDeg = m3d::clampf(manualRollDeg + 6.0f, -60.0f, 60.0f);
                break;
            case 'g':
            case 'G':
                manualOverride = false;
                Serial.println("Control returned to GY-87.");
                break;
            default:
                break;
        }
    }
}

static void handleBootButton(uint32_t nowMs) {
    const bool raw = (digitalRead(cfg::PIN_BUTTON) != LOW); // true = released, false = pressed
    if (raw != btnRawPrev) {
        btnRawPrev = raw;
        btnDebounceMs = nowMs;
    }

    if ((nowMs - btnDebounceMs) >= cfg::BTN_DEBOUNCE_MS && raw != btnStable) {
        btnStable = raw;
        if (!btnStable) {
            // Pressed
            btnPressStartMs = nowMs;
            btnLongHandled = false;
        } else {
            // Released -> short click switches camera
            if (!btnLongHandled) {
                sim.cycleCameraMode();
            }
        }
    }

    if (!btnStable && !btnLongHandled && (nowMs - btnPressStartMs) >= cfg::BTN_LONG_PRESS_MS) {
        btnLongHandled = true;
        if (gy87.state().mpuOk) {
            gy87.tare();
            sim.triggerTareBanner();
            Serial.println("GY-87 level tared via BOOT button.");
        } else {
            sim.reset();
        }
    }
}

static void scanI2cToSerial() {
    Serial.print("I2C scan:");
    int found = 0;
    for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            char hexBuf[8];
            snprintf(hexBuf, sizeof(hexBuf), " 0x%02X", addr);
            Serial.print(hexBuf);
            ++found;
        }
    }
    if (found == 0) {
        Serial.print(" none");
    }
    Serial.println();
}

void setup() {
    Serial.begin(115200);
    pinMode(cfg::PIN_BUTTON, INPUT_PULLUP);

    Wire.begin(cfg::PIN_I2C_SDA, cfg::PIN_I2C_SCL);
    Wire.setClock(cfg::I2C_CLOCK_HZ);

    Serial.println();
    Serial.println("=== ESP32 3D Flight Simulator ===");
    scanI2cToSerial();

    const bool oledOk = oled.begin(Wire);
    Serial.print("OLED: ");
    Serial.println(oledOk ? "OK" : "NOT FOUND");

    if (oledOk) {
        drawBootScreen("INICIALIZANDO I2C", "DETECTANDO GY-87...", 20);
    }

    const bool mpuOk = gy87.begin(Wire);
    const Gy87State& st = gy87.state();
    Serial.print("MPU6050: "); Serial.println(st.mpuOk ? "OK" : "NOT FOUND");
    Serial.print("MAG: ");
    if (st.magType == MagType::HMC5883L) Serial.println("HMC5883L");
    else if (st.magType == MagType::QMC5883L) Serial.println("QMC5883L");
    else Serial.println("NONE");
    Serial.print("BMP180: "); Serial.println(st.bmpOk ? "OK" : "NOT FOUND");

    if (oledOk) {
        char statusLine[32];
        snprintf(statusLine, sizeof(statusLine), "MPU:%s MAG:%s BMP:%s",
                 st.mpuOk ? "OK" : "NO",
                 (st.magType != MagType::NONE) ? "OK" : "--",
                 st.bmpOk ? "OK" : "--");
        if (mpuOk) {
            drawBootScreen(statusLine, "CALIBRANDO PARADO...", 55);
            gy87.calibrate(120);
            drawBootScreen(statusLine, "PRONTO! VOO LIVRE", 100);
            delay(450);
        } else {
            drawBootScreen(statusLine, "MODO DEMO ATIVADO", 100);
            delay(1000);
        }
    } else if (mpuOk) {
        gy87.calibrate(120);
    }

    Serial.println("Commands: [m] camera, [t] tare, [c] calibrate, [r] reset, [+/-] throttle, [w/s/a/d] manual, [g] gyro");
    lastMicros = micros();
}

void loop() {
    const uint32_t nowMs = millis();
    const uint32_t nowUs = micros();
    float dt = static_cast<float>(nowUs - lastMicros) * 1e-6f;
    lastMicros = nowUs;
    dt = m3d::clampf(dt, 0.002f, 0.05f);

    handleSerialCommands();
    handleBootButton(nowMs);

    gy87.update(dt, nowMs);
    const Gy87State& g = gy87.state();

    FlightInput in;
    in.mpuOk = g.mpuOk;
    in.magOk = (g.magType != MagType::NONE);
    in.bmpOk = g.bmpOk;
    in.tempC = g.tempC;
    in.pressPa = g.pressPa;
    in.compassDeg = g.compassDeg;
    in.throttleTrim = throttleTrim;

    if (manualOverride) {
        in.demoMode = false;
        in.ctrlPitchRad = manualPitchDeg * m3d::DEG2RAD;
        in.ctrlRollRad  = manualRollDeg * m3d::DEG2RAD;
        in.ctrlYawRad   = 0.0f;
    } else if (g.mpuOk) {
        in.demoMode = false;
        in.ctrlPitchRad = g.pitchRad;
        in.ctrlRollRad  = g.rollRad;
        in.ctrlYawRad   = g.yawRad;
    } else {
        in.demoMode = true;
    }

    sim.update(in, dt);
    sim.render(fb, in);
    oled.flush(fb);

#if ENABLE_SERIAL_TELEMETRY
    if (nowMs - lastTelemetryMs >= 100) {
        lastTelemetryMs = nowMs;
        const FlightState& fs = sim.state();
        Serial.print("R="); Serial.print(in.ctrlRollRad * m3d::RAD2DEG, 1);
        Serial.print(",P="); Serial.print(in.ctrlPitchRad * m3d::RAD2DEG, 1);
        Serial.print(",HDG="); Serial.print(m3d::wrapDeg360(fs.yawRad * m3d::RAD2DEG), 0);
        Serial.print(",ALT="); Serial.print(fs.pos.y, 1);
        Serial.print(",PTS="); Serial.println(fs.score);
    }
#else
    (void)lastTelemetryMs;
#endif
}
