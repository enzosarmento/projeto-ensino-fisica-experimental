#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "Arduino.h"
#include "Wire.h"

#include "config.h"
#include "math3d.h"
#include "gfx_fb.h"
#include "oled_driver.h"
#include "gy87_driver.h"
#include "flight_sim.h"

static void writeOledPpm(const char* path, const GfxFramebuffer& fb) {
    const int scale = 4;
    const int outW = GfxFramebuffer::WIDTH * scale;
    const int outH = GfxFramebuffer::HEIGHT * scale;

    FILE* f = fopen(path, "wb");
    assert(f != nullptr);
    fprintf(f, "P6\n%d %d\n255\n", outW, outH);

    for (int py = 0; py < outH; ++py) {
        const int y = py / scale;
        const bool isRowGap = (py % scale == scale - 1);
        for (int px = 0; px < outW; ++px) {
            const int x = px / scale;
            const bool isColGap = (px % scale == scale - 1);
            const bool on = fb.getPixel(x, y);

            uint8_t r = 6, g = 10, b = 16; // dark OLED background
            if (on) {
                if (isRowGap || isColGap) {
                    r = 120; g = 195; b = 220; // subtle OLED sub-pixel matrix look
                } else if (y < 16) {
                    // Classic dual-color 0.96" OLED style (yellow top band / cyan lower band) or crisp cyan-white
                    r = 235; g = 245; b = 120;
                } else {
                    r = 150; g = 235; b = 255;
                }
            }
            fputc(r, f);
            fputc(g, f);
            fputc(b, f);
        }
    }
    fclose(f);
}

static void testBmp180BoschReference() {
    // Official Bosch BMP180 datasheet example calibration & raw readings
    Bmp180Calibration cal;
    cal.ac1 = 408;
    cal.ac2 = -72;
    cal.ac3 = -14383;
    cal.ac4 = 32741;
    cal.ac5 = 32757;
    cal.ac6 = 23153;
    cal.b1  = 6190;
    cal.b2  = 4;
    cal.mb  = -32768;
    cal.mc  = -8711;
    cal.md  = 2868;

    float tempC = 0.0f;
    int32_t pressPa = 0;
    bool ok = bmp180Compute(cal, 27898, 23843, 0, tempC, pressPa);
    assert(ok);
    assert(fabsf(tempC - 15.0f) < 0.05f);
    assert(abs(pressPa - 69964) <= 2);
    printf("[PASS] BMP180 datasheet reference: T=%.1f C, P=%d Pa\n", tempC, pressPa);
}

static void testMahonyFilter() {
    MahonyFilter f(2.5f, 0.0f);
    float r = 0, p = 0, y = 0;

    // 1. Level stationary
    for (int i = 0; i < 200; ++i) {
        f.update(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.02f);
    }
    f.getRelativeEuler(r, p, y);
    assert(fabsf(r) < 0.01f && fabsf(p) < 0.01f);

    // 2. Pitch up +30 deg (+X nose tilts up toward +Z => ax = +sin(30), az = cos(30))
    f.reset();
    const float sp30 = sinf(30.0f * m3d::DEG2RAD);
    const float cp30 = cosf(30.0f * m3d::DEG2RAD);
    for (int i = 0; i < 400; ++i) {
        f.update(0.0f, 0.0f, 0.0f, sp30, 0.0f, cp30, 0.02f);
    }
    f.getRelativeEuler(r, p, y);
    assert(fabsf(p * m3d::RAD2DEG - 30.0f) < 1.0f);
    assert(fabsf(r * m3d::RAD2DEG) < 1.0f);

    // 3. Bank right +45 deg (+Y left wing tilts up toward +Z => ay = +sin(45), az = cos(45))
    f.reset();
    const float sr45 = sinf(45.0f * m3d::DEG2RAD);
    const float cr45 = cosf(45.0f * m3d::DEG2RAD);
    for (int i = 0; i < 400; ++i) {
        f.update(0.0f, 0.0f, 0.0f, 0.0f, sr45, cr45, 0.02f);
    }
    f.getRelativeEuler(r, p, y);
    assert(fabsf(r * m3d::RAD2DEG - 45.0f) < 1.0f);
    assert(fabsf(p * m3d::RAD2DEG) < 1.0f);

    // 4. Tare zeroes current tilt
    f.setTare();
    f.getRelativeEuler(r, p, y);
    assert(fabsf(r) < 0.01f && fabsf(p) < 0.01f && fabsf(y) < 0.01f);

    // 5. Gyro integration (+1.0 rad/s around +X for 0.5s => roll +0.5 rad)
    f.reset();
    for (int i = 0; i < 50; ++i) {
        f.update(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f);
    }
    f.getRelativeEuler(r, p, y);
    assert(fabsf(r - 0.5f) < 0.02f);
    printf("[PASS] MahonyFilter orientation, gyro integration, and tare\n");
}

static void testClippingAndFramebuffer() {
    // 3D near-plane clip tests
    m3d::Vec3 a(0.0f, 0.0f, -2.0f);
    m3d::Vec3 b(0.0f, 0.0f, -0.5f);
    assert(!m3d::clipSegmentNearZ(a, b, 0.8f));

    m3d::Vec3 c(-10.0f, 4.0f, -4.2f);
    m3d::Vec3 d( 10.0f, 4.0f,  5.8f);
    assert(m3d::clipSegmentNearZ(c, d, 0.8f));
    assert(fabsf(c.z - 0.8f) < 1e-4f);
    assert(fabsf(c.x - 0.0f) < 1e-4f);

    // 2D clip bounds & HUD protection
    GfxFramebuffer fb;
    fb.clear(false);
    fb.setClipRect(0, cfg::HUD_TOP_H, cfg::SCREEN_W - 1, cfg::SCREEN_H - 1);
    fb.drawLine(-2000, -2000, 2000, 2000, true);
    fb.drawDashedLine(2000, -100, -500, 300, 3, 3, true);
    for (int y = 0; y < cfg::HUD_TOP_H; ++y) {
        for (int x = 0; x < cfg::SCREEN_W; ++x) {
            assert(!fb.getPixel(x, y));
        }
    }
    fb.resetClipRect();
    printf("[PASS] 3D near-plane clipping and 2D Cohen-Sutherland bounds\n");
}

static void testFlightPhysicsAndRingScoring() {
    FlightSimulator sim;
    FlightInput in;
    in.mpuOk = true;
    in.magOk = true;
    in.bmpOk = true;

    // 1. Fly straight into initial ring at (0, 40, 110) from (0, 38, -60)
    in.ctrlPitchRad = 0.012f;
    in.ctrlRollRad  = 0.0f;
    for (int i = 0; i < 300; ++i) {
        sim.update(in, 0.016f);
    }
    assert(sim.state().ringsHit >= 1);
    assert(sim.state().score >= 100);

    // 2. Dive increases speed above cruise
    sim.reset();
    in.ctrlPitchRad = -0.55f;
    in.ctrlRollRad  = 0.0f;
    for (int i = 0; i < 60; ++i) {
        sim.update(in, 0.02f);
    }
    assert(sim.state().speedMps > cfg::CRUISE_SPEED_MPS + 4.0f);

    // 3. Bank right produces positive yaw turn
    sim.reset();
    in.ctrlPitchRad = 0.0f;
    in.ctrlRollRad  = 0.55f;
    for (int i = 0; i < 50; ++i) {
        sim.update(in, 0.02f);
    }
    assert(sim.state().yawRad > 0.25f);

    // 4. Long-run stability (10,000 steps)
    for (int i = 0; i < 10000; ++i) {
        in.ctrlPitchRad = 0.45f * sinf(i * 0.03f);
        in.ctrlRollRad  = 0.70f * cosf(i * 0.02f);
        sim.update(in, 0.016f);
        const FlightState& s = sim.state();
        assert(isfinite(s.pos.x) && isfinite(s.pos.y) && isfinite(s.pos.z));
        assert(isfinite(s.speedMps));
        assert(s.pos.y >= cfg::MIN_ALTITUDE_M);
    }
    printf("[PASS] Flight physics stability, diving acceleration, turn, and ring scoring\n");
}

static void generateVisualPreviews() {
    FlightSimulator sim;
    FlightInput in;
    in.mpuOk   = true;
    in.magOk   = true;
    in.bmpOk   = true;
    in.tempC   = 24.6f;
    in.pressPa = 101180;
    in.throttleTrim = 0.5f;

    // Position plane banking gently toward the initial target ring for an expressive Chase shot
    in.ctrlRollRad  = 0.38f;
    in.ctrlPitchRad = 0.10f;
    in.ctrlYawRad   = 0.28f;
    for (int i = 0; i < 45; ++i) {
        sim.update(in, 0.02f);
    }

    GfxFramebuffer fb;

    sim.setCameraMode(CameraMode::CHASE);
    sim.render(fb, in);
    writeOledPpm("/tmp/preview_chase.ppm", fb);

    sim.setCameraMode(CameraMode::COCKPIT);
    sim.render(fb, in);
    writeOledPpm("/tmp/preview_cockpit.ppm", fb);

    sim.setCameraMode(CameraMode::ATTITUDE);
    sim.render(fb, in);
    writeOledPpm("/tmp/preview_attitude.ppm", fb);

    printf("[PASS] Rendered 3 preview frames to /tmp/preview_*.ppm\n");
}

int main() {
    testBmp180BoschReference();
    testMahonyFilter();
    testClippingAndFramebuffer();
    testFlightPhysicsAndRingScoring();
    generateVisualPreviews();
    printf("ALL TESTS PASSED\n");
    return 0;
}
