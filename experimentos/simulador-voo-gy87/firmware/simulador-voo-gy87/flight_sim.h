#pragma once

#include <stdint.h>
#include <math.h>
#include "config.h"
#include "math3d.h"
#include "gfx_fb.h"

// ============================================================================
// 3D Flight Simulator Engine (Physics, Procedural World, Wireframe Renderer)
// 100% portable C++ — runs identically on ESP32 and host verification harness.
// ============================================================================

enum class CameraMode : uint8_t {
    CHASE    = 0, // 3rd person chase camera
    COCKPIT  = 1, // 1st person cockpit HUD
    ATTITUDE = 2  // 3D attitude inspector + GY-87 telemetry
};

struct FlightInput {
    float ctrlPitchRad  = 0.0f; // >0 climb
    float ctrlRollRad   = 0.0f; // >0 bank right
    float ctrlYawRad    = 0.0f; // sensor relative yaw (used in attitude view & rudder assist)
    float rudderInput   = 0.0f; // [-1, 1] optional manual rudder
    float throttleTrim  = 0.0f; // [-1, 1] speed trim
    float tempC         = 25.0f;
    int32_t pressPa     = 101325;
    float compassDeg    = 0.0f;
    bool mpuOk          = false;
    bool magOk          = false;
    bool bmpOk          = false;
    bool demoMode       = false;
};

struct FlightState {
    m3d::Vec3 pos{0.0f, 38.0f, -60.0f};
    float rollRad   = 0.0f;
    float pitchRad  = 0.0f;
    float yawRad    = 0.0f;
    float speedMps  = cfg::CRUISE_SPEED_MPS;

    // Smoothed chase camera state
    m3d::Vec3 camPos{0.0f, 41.0f, -75.0f};
    float camRollRad  = 0.0f;
    float camPitchRad = -0.06f;
    float camYawRad   = 0.0f;

    // Target ring & gameplay
    m3d::Vec3 ringPos{0.0f, 42.0f, 110.0f};
    float ringYawRad    = 0.0f;
    uint32_t score      = 0;
    uint16_t ringsHit   = 0;
    float ringFlashSec  = 0.0f;
    float tareFlashSec  = 0.0f;
    float elapsedSec    = 0.0f;

    bool stallWarn      = false;
    bool lowAltWarn     = false;
};

class FlightSimulator {
public:
    FlightSimulator() {
        reset();
    }

    void reset() {
        state_ = FlightState();
        camMode_ = CameraMode::CHASE;
        spawnNextRing(true);
        snapCamera();
    }

    void setCameraMode(CameraMode mode) {
        camMode_ = mode;
    }

    void cycleCameraMode() {
        uint8_t next = (static_cast<uint8_t>(camMode_) + 1) % 3;
        camMode_ = static_cast<CameraMode>(next);
    }

    CameraMode cameraMode() const { return camMode_; }
    const FlightState& state() const { return state_; }

    void triggerTareBanner() {
        state_.tareFlashSec = 1.4f;
    }

    void update(const FlightInput& rawIn, float dt) {
        if (!isfinite(dt) || dt <= 0.0f) return;
        dt = m3d::clampf(dt, 0.001f, 0.08f);
        state_.elapsedSec += dt;

        if (state_.ringFlashSec > 0.0f) {
            state_.ringFlashSec = fmaxf(0.0f, state_.ringFlashSec - dt);
        }
        if (state_.tareFlashSec > 0.0f) {
            state_.tareFlashSec = fmaxf(0.0f, state_.tareFlashSec - dt);
        }

        FlightInput in = rawIn;
        if (in.demoMode) {
            // Smooth autonomous figure-8 / sweeping banked flight for testing without sensor
            const float t = state_.elapsedSec;
            in.ctrlRollRad  = 0.42f * sinf(t * 0.45f);
            in.ctrlPitchRad = 0.14f * sinf(t * 0.70f + 0.5f);
            in.ctrlYawRad   = state_.yawRad;
        }

        const float maxPitch = cfg::MAX_CTRL_PITCH_DEG * m3d::DEG2RAD;
        const float maxRoll  = cfg::MAX_CTRL_ROLL_DEG * m3d::DEG2RAD;

        const float targetPitch = m3d::clampf(in.ctrlPitchRad, -maxPitch, maxPitch);
        const float targetRoll  = m3d::clampf(in.ctrlRollRad, -maxRoll, maxRoll);

        // Smooth attitude response
        const float attAlpha = 1.0f - expf(-8.5f * dt);
        state_.pitchRad = m3d::lerpf(state_.pitchRad, targetPitch, attAlpha);
        state_.rollRad  = m3d::lerpf(state_.rollRad, targetRoll, attAlpha);

        // Energy conservation: diving accelerates, climbing decelerates
        const float cruiseTarget = m3d::clampf(
            cfg::CRUISE_SPEED_MPS + in.throttleTrim * 26.0f,
            cfg::STALL_SPEED_MPS + 4.0f,
            cfg::MAX_SPEED_MPS - 10.0f
        );
        const float gravityAccel = -28.0f * sinf(state_.pitchRad);
        const float dragAccel    = 0.65f * (cruiseTarget - state_.speedMps);
        state_.speedMps = m3d::clampf(
            state_.speedMps + (gravityAccel + dragAccel) * dt,
            cfg::MIN_SPEED_MPS,
            cfg::MAX_SPEED_MPS
        );

        state_.stallWarn = (state_.speedMps < cfg::STALL_SPEED_MPS);
        if (state_.stallWarn) {
            // Gentle nose drop during stall
            state_.pitchRad = m3d::lerpf(state_.pitchRad, -0.25f, 1.8f * dt);
        }

        // Coordinated turn from bank angle + optional rudder input
        const float yawRate = cfg::K_TURN_RATE * sinf(state_.rollRad) +
                              cfg::K_RUDDER_RATE * m3d::clampf(in.rudderInput, -1.0f, 1.0f);
        state_.yawRad = m3d::wrapAngleRad(state_.yawRad + yawRate * dt);

        // Forward velocity vector along aircraft nose (+Z local)
        const m3d::Vec3 forward = m3d::localToWorld(
            m3d::Vec3(0.0f, 0.0f, 1.0f),
            state_.rollRad,
            state_.pitchRad,
            state_.yawRad
        );

        state_.pos = state_.pos + forward * (state_.speedMps * dt);

        // Safe ground floor & finite guards
        if (!isfinite(state_.pos.x) || !isfinite(state_.pos.y) || !isfinite(state_.pos.z)) {
            state_.pos = m3d::Vec3(0.0f, 38.0f, 0.0f);
        }
        if (state_.pos.y < cfg::MIN_ALTITUDE_M) {
            state_.pos.y = cfg::MIN_ALTITUDE_M;
            if (state_.pitchRad < 0.0f) {
                state_.pitchRad *= 0.4f;
            }
        }
        if (state_.pos.y > 450.0f) {
            state_.pos.y = 450.0f;
        }
        state_.lowAltWarn = (state_.pos.y < cfg::LOW_ALT_WARN_M);

        // Check ring capture (generous cylinder/sphere radius 14m)
        const m3d::Vec3 toRing = state_.ringPos - state_.pos;
        if (toRing.lenSq() <= (14.5f * 14.5f)) {
            state_.score += 100;
            state_.ringsHit += 1;
            state_.ringFlashSec = 1.2f;
            spawnNextRing(false);
        } else if (toRing.lenSq() > (340.0f * 340.0f)) {
            // Reposition ring ahead if player flew far away
            spawnNextRing(false);
        }

        // Smooth chase camera update
        const float camAlpha = 1.0f - expf(-6.0f * dt);
        const float yawDiff = m3d::wrapAngleRad(state_.yawRad - state_.camYawRad);
        state_.camYawRad   = m3d::wrapAngleRad(state_.camYawRad + yawDiff * camAlpha);
        state_.camPitchRad = m3d::lerpf(state_.camPitchRad, state_.pitchRad * 0.55f - 0.03f, camAlpha);
        state_.camRollRad  = m3d::lerpf(state_.camRollRad, state_.rollRad * 0.25f, camAlpha);

        const m3d::Vec3 camFwd = m3d::localToWorld(
            m3d::Vec3(0.0f, 0.0f, 1.0f),
            0.0f,
            state_.camPitchRad,
            state_.camYawRad
        );
        m3d::Vec3 desiredCam = state_.pos - camFwd * 11.2f + m3d::Vec3(0.0f, 1.85f, 0.0f);
        if (desiredCam.y < 1.5f) desiredCam.y = 1.5f;
        state_.camPos = desiredCam;
    }

    void render(GfxFramebuffer& fb, const FlightInput& in) const {
        fb.clear(false);
        fb.resetClipRect();

        if (camMode_ == CameraMode::ATTITUDE) {
            renderAttitudeInspector(fb, in);
            return;
        }

        // Clip 3D world rendering below the top HUD bar
        fb.setClipRect(0, cfg::HUD_TOP_H, cfg::SCREEN_W - 1, cfg::SCREEN_H - 1);

        if (camMode_ == CameraMode::CHASE) {
            renderChaseView(fb, in);
        } else {
            renderCockpitView(fb, in);
        }

        // Restore full screen for top HUD & status popups
        fb.resetClipRect();
        renderTopHud(fb);
        renderAlerts(fb, in);
    }

private:
    static constexpr float Z_NEAR = 0.8f;

    FlightState state_;
    CameraMode camMode_ = CameraMode::CHASE;

    // Stylized 3D fighter jet mesh (local frame: +X right wing, +Y up, +Z nose)
    static void drawJetModel(GfxFramebuffer& fb,
                             const m3d::Vec3& modelPos,
                             float roll, float pitch, float yaw,
                             const m3d::Vec3& camPos,
                             float camRoll, float camPitch, float camYaw,
                             float focalLen, float cx, float cy,
                             bool drawAfterburner, float elapsedSec) {
        static const m3d::Vec3 VERTS[19] = {
            {  0.0f,  0.00f,  4.6f }, // 0: Nose tip
            {  0.0f,  0.72f,  2.2f }, // 1: Canopy front
            {  0.0f,  1.05f,  0.6f }, // 2: Canopy peak
            {  0.0f,  0.62f, -1.3f }, // 3: Canopy rear
            { -0.68f, 0.00f,  1.3f }, // 4: Left fuselage mid
            {  0.68f, 0.00f,  1.3f }, // 5: Right fuselage mid
            {  0.0f, -0.52f,  1.2f }, // 6: Ventral front
            {  0.0f, -0.40f, -2.7f }, // 7: Ventral rear
            {  0.0f,  0.14f, -3.7f }, // 8: Exhaust nozzle center
            {  4.35f,-0.08f, -1.3f }, // 9: Right wingtip
            {  0.75f,-0.04f, -1.6f }, // 10: Right wing trailing root
            { -4.35f,-0.08f, -1.3f }, // 11: Left wingtip
            { -0.75f,-0.04f, -1.6f }, // 12: Left wing trailing root
            {  1.95f, 0.06f, -3.8f }, // 13: Right h-stab tip
            {  0.38f, 0.10f, -2.8f }, // 14: Right h-stab root
            { -1.95f, 0.06f, -3.8f }, // 15: Left h-stab tip
            { -0.38f, 0.10f, -2.8f }, // 16: Left h-stab root
            {  0.0f,  1.88f, -3.7f }, // 17: Vertical tail tip
            {  0.0f,  0.42f, -2.2f }  // 18: Vertical tail leading root
        };

        static const uint8_t EDGES[29][2] = {
            // Nose cone
            {0, 1}, {0, 4}, {0, 5}, {0, 6},
            // Canopy
            {1, 2}, {2, 3}, {3, 18}, {1, 4}, {1, 5}, {2, 4}, {2, 5},
            // Swept wings
            {5, 9}, {9, 10}, {5, 10},
            {4, 11}, {11, 12}, {4, 12},
            // Aft fuselage
            {6, 7}, {7, 8}, {10, 14}, {14, 8}, {12, 16}, {16, 8},
            // Horizontal stabilizers
            {14, 13}, {13, 8}, {16, 15}, {15, 8},
            // Vertical tail fin
            {18, 17}, {17, 8}
        };

        m3d::Vec3 camVerts[19];
        for (int i = 0; i < 19; ++i) {
            const m3d::Vec3 worldP = modelPos + m3d::localToWorld(VERTS[i], roll, pitch, yaw);
            camVerts[i] = m3d::worldToCamera(worldP, camPos, camRoll, camPitch, camYaw);
        }

        for (int e = 0; e < 29; ++e) {
            drawSeg3D(fb, camVerts[EDGES[e][0]], camVerts[EDGES[e][1]], focalLen, cx, cy, false);
        }

        if (drawAfterburner) {
            const float pulse = 0.7f + 0.5f * sinf(elapsedSec * 36.0f);
            const m3d::Vec3 flameTipLocal(0.0f, 0.14f, -3.7f - 1.4f * pulse);
            const m3d::Vec3 flameL(-0.22f, 0.14f, -3.7f);
            const m3d::Vec3 flameR( 0.22f, 0.14f, -3.7f);
            const m3d::Vec3 tipCam = m3d::worldToCamera(
                modelPos + m3d::localToWorld(flameTipLocal, roll, pitch, yaw),
                camPos, camRoll, camPitch, camYaw);
            const m3d::Vec3 lCam = m3d::worldToCamera(
                modelPos + m3d::localToWorld(flameL, roll, pitch, yaw),
                camPos, camRoll, camPitch, camYaw);
            const m3d::Vec3 rCam = m3d::worldToCamera(
                modelPos + m3d::localToWorld(flameR, roll, pitch, yaw),
                camPos, camRoll, camPitch, camYaw);
            drawSeg3D(fb, lCam, tipCam, focalLen, cx, cy, false);
            drawSeg3D(fb, rCam, tipCam, focalLen, cx, cy, false);
        }
    }

    static void drawSeg3D(GfxFramebuffer& fb,
                          m3d::Vec3 a, m3d::Vec3 b,
                          float focalLen, float cx, float cy,
                          bool dashed) {
        if (!m3d::clipSegmentNearZ(a, b, Z_NEAR)) return;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        m3d::projectPoint(a, focalLen, cx, cy, x0, y0);
        m3d::projectPoint(b, focalLen, cx, cy, x1, y1);
        if (dashed) {
            fb.drawDashedLine(x0, y0, x1, y1, 2, 6, true);
        } else {
            fb.drawLine(x0, y0, x1, y1, true);
        }
    }

    static void drawWorldSeg3D(GfxFramebuffer& fb,
                               const m3d::Vec3& wa, const m3d::Vec3& wb,
                               const m3d::Vec3& camPos,
                               float camRoll, float camPitch, float camYaw,
                               float focalLen, float cx, float cy,
                               bool dashed = false) {
        const m3d::Vec3 ca = m3d::worldToCamera(wa, camPos, camRoll, camPitch, camYaw);
        const m3d::Vec3 cb = m3d::worldToCamera(wb, camPos, camRoll, camPitch, camYaw);
        drawSeg3D(fb, ca, cb, focalLen, cx, cy, dashed);
    }

    static uint32_t cellHash(int32_t gx, int32_t gz) {
        uint32_t h = static_cast<uint32_t>(gx * 73856093) ^ static_cast<uint32_t>(gz * 19349663);
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        return h;
    }

    void renderWorld(GfxFramebuffer& fb,
                     const m3d::Vec3& camPos,
                     float camRoll, float camPitch, float camYaw,
                     float focalLen, float cx, float cy) const {
        // 1. Horizon reference line at far distance
        const float hDist = 900.0f;
        const m3d::Vec3 hL(-hDist, 0.0f, hDist);
        const m3d::Vec3 hR( hDist, 0.0f, hDist);
        const m3d::Vec3 hB(-hDist, 0.0f, -hDist);
        const m3d::Vec3 hF( hDist, 0.0f, -hDist);
        const m3d::Vec3 horCenter(camPos.x, 0.0f, camPos.z);
        drawWorldSeg3D(fb, horCenter + hL, horCenter + hR, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy, true);
        drawWorldSeg3D(fb, horCenter + hR, horCenter + hF, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy, true);
        drawWorldSeg3D(fb, horCenter + hF, horCenter + hB, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy, true);
        drawWorldSeg3D(fb, horCenter + hB, horCenter + hL, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy, true);

        // 2. Ground perspective grid (60m spacing) around camera
        const float gridStep = 60.0f;
        const int32_t baseX = static_cast<int32_t>(floorf(camPos.x / gridStep));
        const int32_t baseZ = static_cast<int32_t>(floorf(camPos.z / gridStep));
        const int halfSpan = 4;
        const float minX = static_cast<float>(baseX - halfSpan) * gridStep;
        const float maxX = static_cast<float>(baseX + halfSpan) * gridStep;
        const float minZ = static_cast<float>(baseZ - halfSpan) * gridStep;
        const float maxZ = static_cast<float>(baseZ + halfSpan) * gridStep;

        for (int i = -halfSpan; i <= halfSpan; ++i) {
            const float gx = static_cast<float>(baseX + i) * gridStep;
            drawWorldSeg3D(fb, m3d::Vec3(gx, 0.0f, minZ), m3d::Vec3(gx, 0.0f, maxZ),
                           camPos, camRoll, camPitch, camYaw, focalLen, cx, cy, true);

            const float gz = static_cast<float>(baseZ + i) * gridStep;
            drawWorldSeg3D(fb, m3d::Vec3(minX, 0.0f, gz), m3d::Vec3(maxX, 0.0f, gz),
                           camPos, camRoll, camPitch, camYaw, focalLen, cx, cy, true);
        }

        // 3. Runway near origin (x in [-10, 10], z in [0, 270])
        if (fabsf(camPos.x) < 420.0f && fabsf(camPos.z - 135.0f) < 460.0f) {
            drawWorldSeg3D(fb, m3d::Vec3(-10.0f, 0.1f, 0.0f), m3d::Vec3(-10.0f, 0.1f, 270.0f),
                           camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
            drawWorldSeg3D(fb, m3d::Vec3( 10.0f, 0.1f, 0.0f), m3d::Vec3( 10.0f, 0.1f, 270.0f),
                           camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
            drawWorldSeg3D(fb, m3d::Vec3(-10.0f, 0.1f, 0.0f), m3d::Vec3( 10.0f, 0.1f, 0.0f),
                           camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
            drawWorldSeg3D(fb, m3d::Vec3(-10.0f, 0.1f, 270.0f), m3d::Vec3(10.0f, 0.1f, 270.0f),
                           camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
            for (int c = 15; c < 260; c += 35) {
                drawWorldSeg3D(fb,
                               m3d::Vec3(0.0f, 0.1f, static_cast<float>(c)),
                               m3d::Vec3(0.0f, 0.1f, static_cast<float>(c + 15)),
                               camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
            }
        }

        // 4. Procedural wireframe mountains (150m cells, keeping runway corridor clear)
        const float mCell = 150.0f;
        const int32_t mBaseX = static_cast<int32_t>(floorf(camPos.x / mCell));
        const int32_t mBaseZ = static_cast<int32_t>(floorf(camPos.z / mCell));
        for (int mz = -2; mz <= 2; ++mz) {
            for (int mx = -2; mx <= 2; ++mx) {
                const int32_t cxIdx = mBaseX + mx;
                const int32_t czIdx = mBaseZ + mz;
                const uint32_t h = cellHash(cxIdx, czIdx);
                if ((h & 0x3u) != 0u) continue; // ~25% of cells have a peak

                const float px = (static_cast<float>(cxIdx) + 0.5f) * mCell;
                const float pz = (static_cast<float>(czIdx) + 0.5f) * mCell;
                // Keep runway corridor clear
                if (fabsf(px) < 95.0f && pz > -90.0f && pz < 360.0f) continue;

                const float height = 28.0f + static_cast<float>((h >> 4) & 0x3Fu) * 0.9f;
                const float halfBase = 42.0f + static_cast<float>((h >> 10) & 0x1Fu);
                const m3d::Vec3 peak(px, height, pz);
                const m3d::Vec3 c0(px - halfBase, 0.0f, pz - halfBase);
                const m3d::Vec3 c1(px + halfBase, 0.0f, pz - halfBase);
                const m3d::Vec3 c2(px + halfBase, 0.0f, pz + halfBase);
                const m3d::Vec3 c3(px - halfBase, 0.0f, pz + halfBase);

                drawWorldSeg3D(fb, peak, c0, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
                drawWorldSeg3D(fb, peak, c1, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
                drawWorldSeg3D(fb, peak, c2, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
                drawWorldSeg3D(fb, peak, c3, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
                drawWorldSeg3D(fb, c0, c1, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
                drawWorldSeg3D(fb, c1, c2, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
                drawWorldSeg3D(fb, c2, c3, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
                drawWorldSeg3D(fb, c3, c0, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
            }
        }

        // 5. Target 3D Octagonal Ring
        renderTargetRing(fb, camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
    }

    void renderTargetRing(GfxFramebuffer& fb,
                          const m3d::Vec3& camPos,
                          float camRoll, float camPitch, float camYaw,
                          float focalLen, float cx, float cy) const {
        const float r = 11.0f;
        m3d::Vec3 pts[8];
        for (int i = 0; i < 8; ++i) {
            const float a = static_cast<float>(i) * (m3d::TWO_PI_F / 8.0f);
            const m3d::Vec3 local(r * cosf(a), r * sinf(a), 0.0f);
            pts[i] = state_.ringPos + m3d::rotateYaw(local, state_.ringYawRad);
        }
        for (int i = 0; i < 8; ++i) {
            drawWorldSeg3D(fb, pts[i], pts[(i + 1) & 7],
                           camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
        }
        // Subtle inner cross ticks for visibility at long distance
        drawWorldSeg3D(fb,
                       state_.ringPos + m3d::rotateYaw(m3d::Vec3(-3.0f, 0.0f, 0.0f), state_.ringYawRad),
                       state_.ringPos + m3d::rotateYaw(m3d::Vec3( 3.0f, 0.0f, 0.0f), state_.ringYawRad),
                       camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
        drawWorldSeg3D(fb,
                       state_.ringPos + m3d::Vec3(0.0f, -3.0f, 0.0f),
                       state_.ringPos + m3d::Vec3(0.0f,  3.0f, 0.0f),
                       camPos, camRoll, camPitch, camYaw, focalLen, cx, cy);
    }

    void renderRingIndicator(GfxFramebuffer& fb,
                             const m3d::Vec3& camPos,
                             float camRoll, float camPitch, float camYaw,
                             float focalLen, float cx, float cy) const {
        const m3d::Vec3 rc = m3d::worldToCamera(state_.ringPos, camPos, camRoll, camPitch, camYaw);
        float sx = 0.0f, sy = 0.0f;
        if (rc.z > 0.5f) {
            sx = cx + (rc.x * focalLen) / rc.z;
            sy = cy - (rc.y * focalLen) / rc.z;
            if (sx >= 6.0f && sx <= cfg::SCREEN_W - 6.0f &&
                sy >= cfg::HUD_TOP_H + 4.0f && sy <= cfg::SCREEN_H - 6.0f) {
                return; // Ring is already on screen
            }
        } else {
            // Ring is behind camera: push arrow laterally toward ring side
            sx = (rc.x >= 0.0f) ? 124.0f : 4.0f;
            sy = 37.0f;
        }
        const int ix = static_cast<int>(m3d::clampf(sx, 4.0f, cfg::SCREEN_W - 7.0f));
        const int iy = static_cast<int>(m3d::clampf(sy, cfg::HUD_TOP_H + 2.0f, cfg::SCREEN_H - 7.0f));
        const char* arrow = "^";
        if (sx < 6.0f) arrow = "<";
        else if (sx > cfg::SCREEN_W - 6.0f) arrow = ">";
        else if (sy < cfg::HUD_TOP_H + 4.0f) arrow = "^";
        else arrow = "V";
        fb.drawText(ix, iy, arrow, 1, true);
    }

    void renderChaseView(GfxFramebuffer& fb, const FlightInput&) const {
        const float focalLen = 68.0f;
        const float cx = 64.0f;
        const float cy = 37.0f;

        renderWorld(fb, state_.camPos, state_.camRollRad, state_.camPitchRad, state_.camYawRad,
                    focalLen, cx, cy);

        const bool afterburner = (state_.speedMps > 62.0f);
        drawJetModel(fb,
                     state_.pos, state_.rollRad, state_.pitchRad, state_.yawRad,
                     state_.camPos, state_.camRollRad, state_.camPitchRad, state_.camYawRad,
                     focalLen, cx, cy, afterburner, state_.elapsedSec);

        renderRingIndicator(fb, state_.camPos, state_.camRollRad, state_.camPitchRad, state_.camYawRad,
                            focalLen, cx, cy);
    }

    void renderCockpitView(GfxFramebuffer& fb, const FlightInput&) const {
        const float focalLen = 74.0f;
        const float cx = 64.0f;
        const float cy = 37.0f;
        const m3d::Vec3 eyePos = state_.pos + m3d::localToWorld(
            m3d::Vec3(0.0f, 0.7f, 1.8f), state_.rollRad, state_.pitchRad, state_.yawRad);

        renderWorld(fb, eyePos, state_.rollRad, state_.pitchRad, state_.yawRad, focalLen, cx, cy);
        renderRingIndicator(fb, eyePos, state_.rollRad, state_.pitchRad, state_.yawRad, focalLen, cx, cy);

        // Artificial horizon + pitch ladder in HUD center
        const float cr = cosf(-state_.rollRad);
        const float sr = sinf(-state_.rollRad);
        const float pitchPxPerRad = focalLen;

        auto drawLadderBar = [&](float pitchDeg, int halfW, int gapW, bool dashed) {
            const float dPitch = (pitchDeg * m3d::DEG2RAD) - state_.pitchRad;
            const float yOff = -dPitch * pitchPxPerRad;
            if (fabsf(yOff) > 26.0f) return;

            auto rotPt = [&](float lx, float ly, int& ox, int& oy) {
                ox = static_cast<int>(lroundf(cx + lx * cr - ly * sr));
                oy = static_cast<int>(lroundf(cy + lx * sr + ly * cr));
            };

            int x0, y0, x1, y1;
            rotPt(static_cast<float>(-halfW), yOff, x0, y0);
            rotPt(static_cast<float>(-gapW),  yOff, x1, y1);
            if (dashed) fb.drawDashedLine(x0, y0, x1, y1, 2, 2);
            else        fb.drawLine(x0, y0, x1, y1);

            rotPt(static_cast<float>(gapW),  yOff, x0, y0);
            rotPt(static_cast<float>(halfW), yOff, x1, y1);
            if (dashed) fb.drawDashedLine(x0, y0, x1, y1, 2, 2);
            else        fb.drawLine(x0, y0, x1, y1);
        };

        drawLadderBar(  0.0f, 22, 6, false);
        drawLadderBar( 15.0f, 14, 5, false);
        drawLadderBar(-15.0f, 14, 5, true);
        drawLadderBar( 30.0f, 11, 5, false);
        drawLadderBar(-30.0f, 11, 5, true);

        // Fixed aircraft boresight reticle -v-
        fb.drawHLine(57, 37, 4);
        fb.drawHLine(68, 37, 4);
        fb.drawLine(62, 37, 64, 39);
        fb.drawLine(66, 37, 64, 39);

        // Cockpit side brackets (Speed left, Alt right)
        fb.drawVLine(18, 22, 30);
        fb.drawHLine(16, 37, 3);
        const int knots = static_cast<int>(lroundf(state_.speedMps * 1.94384f));
        fb.fillRect(1, 34, 15, 7, false);
        fb.drawInt(2, 35, knots);

        fb.drawVLine(109, 22, 30);
        fb.drawHLine(109, 37, 3);
        const int altM = static_cast<int>(lroundf(state_.pos.y));
        fb.fillRect(112, 34, 15, 7, false);
        fb.drawInt(113, 35, altM);
    }

    void renderAttitudeInspector(GfxFramebuffer& fb, const FlightInput& in) const {
        // Top title bar
        fb.drawText(2, 2, "GY-87 3D", 1, true);
        fb.drawText(54, 2, in.mpuOk ? "MPU:OK" : "DEMO", 1, true);
        fb.drawText(86, 2, in.magOk ? "MAG" : "---", 1, true);
        fb.drawText(106, 2, in.bmpOk ? "BMP" : "---", 1, true);
        fb.drawHLine(0, 9, cfg::SCREEN_W);

        // Right telemetry pane (x = 84..127)
        fb.drawVLine(82, 10, 54);
        const int rollDeg  = static_cast<int>(lroundf(in.ctrlRollRad * m3d::RAD2DEG));
        const int pitchDeg = static_cast<int>(lroundf(in.ctrlPitchRad * m3d::RAD2DEG));
        const int yawDeg   = static_cast<int>(lroundf(m3d::wrapDeg360(in.ctrlYawRad * m3d::RAD2DEG)));

        fb.drawText(85, 13, "R:", 1, true);
        fb.drawInt(94, 13, rollDeg);

        fb.drawText(85, 22, "P:", 1, true);
        fb.drawInt(94, 22, pitchDeg);

        fb.drawText(85, 31, "Y:", 1, true);
        fb.drawInt(94, 31, yawDeg);

        fb.drawText(85, 42, "T:", 1, true);
        fb.drawFloat1(94, 42, in.tempC);

        const int hpa = static_cast<int>(lroundf(static_cast<float>(in.pressPa) * 0.01f));
        fb.drawText(85, 51, "H:", 1, true);
        fb.drawInt(94, 51, hpa);

        // Left 3D model viewport (x = 0..81, y = 10..63)
        fb.setClipRect(0, 10, 81, 63);
        const float cx = 41.0f;
        const float cy = 37.0f;
        const float focalLen = 78.0f;
        const m3d::Vec3 camPos(0.0f, 2.2f, -12.5f);
        const float camPitch = -0.16f;

        // Reference ground cross under aircraft
        drawWorldSeg3D(fb, m3d::Vec3(-5.0f, -2.5f, 0.0f), m3d::Vec3(5.0f, -2.5f, 0.0f),
                       camPos, 0.0f, camPitch, 0.0f, focalLen, cx, cy, true);
        drawWorldSeg3D(fb, m3d::Vec3(0.0f, -2.5f, -5.0f), m3d::Vec3(0.0f, -2.5f, 5.0f),
                       camPos, 0.0f, camPitch, 0.0f, focalLen, cx, cy, true);

        const float modelRoll  = in.demoMode ? (0.4f * sinf(state_.elapsedSec)) : in.ctrlRollRad;
        const float modelPitch = in.demoMode ? (0.25f * cosf(state_.elapsedSec * 0.8f)) : in.ctrlPitchRad;
        const float modelYaw   = in.demoMode ? (state_.elapsedSec * 0.6f) : in.ctrlYawRad;

        drawJetModel(fb,
                     m3d::Vec3(0.0f, 0.0f, 0.0f),
                     modelRoll, modelPitch, modelYaw,
                     camPos, 0.0f, camPitch, 0.0f,
                     focalLen, cx, cy, false, state_.elapsedSec);

        fb.resetClipRect();
    }

    void renderTopHud(GfxFramebuffer& fb) const {
        // Speed in knots (left)
        const int knots = static_cast<int>(lroundf(state_.speedMps * 1.94384f));
        char spdBuf[10];
        GfxFramebuffer::intToStr(knots, spdBuf, sizeof(spdBuf));
        fb.drawText(1, 2, spdBuf, 1, true);
        fb.drawText(1 + fb.measureTextWidth(spdBuf) + 1, 2, "K", 1, true);

        // Sliding compass tape (center: x=24..60)
        const float hdgDeg = m3d::wrapDeg360(state_.yawRad * m3d::RAD2DEG);
        const int tapeX0 = 24;
        const int tapeX1 = 60;
        const int tapeCx = (tapeX0 + tapeX1) / 2;
        const float pxPerDeg = 0.45f; // ~40 deg visible half-width

        fb.setClipRect(tapeX0, 0, tapeX1, 9);
        for (int deg = -180; deg <= 540; deg += 15) {
            const float diff = static_cast<float>(deg) - hdgDeg;
            if (diff < -45.0f || diff > 45.0f) continue;
            const int x = tapeCx + static_cast<int>(lroundf(diff * pxPerDeg));
            const int normDeg = ((deg % 360) + 360) % 360;
            if (normDeg == 0)        fb.drawText(x - 1, 2, "N");
            else if (normDeg == 90)  fb.drawText(x - 1, 2, "E");
            else if (normDeg == 180) fb.drawText(x - 1, 2, "S");
            else if (normDeg == 270) fb.drawText(x - 1, 2, "W");
            else if ((normDeg % 45) == 0) fb.drawVLine(x, 4, 4);
            else fb.drawVLine(x, 6, 2);
        }
        fb.resetClipRect();
        // Center lubber notch
        fb.setPixel(tapeCx, 0, true);
        fb.setPixel(tapeCx - 1, 0, true);
        fb.setPixel(tapeCx + 1, 0, true);
        fb.setPixel(tapeCx, 1, true);

        // Altitude (meters)
        const int altM = static_cast<int>(lroundf(state_.pos.y));
        fb.drawText(65, 2, "A:", 1, true);
        fb.drawInt(73, 2, altM);

        // Score (points)
        fb.drawText(93, 2, "P:", 1, true);
        fb.drawInt(101, 2, static_cast<int>(state_.score));

        // Camera indicator
        const char* camTag = (camMode_ == CameraMode::CHASE) ? "3P" : "1P";
        fb.drawText(119, 2, camTag, 1, true);

        // HUD separator line
        fb.drawHLine(0, cfg::HUD_TOP_H - 1, cfg::SCREEN_W);
    }

    void renderAlerts(GfxFramebuffer& fb, const FlightInput& in) const {
        if (state_.ringFlashSec > 0.0f) {
            fb.drawText(54, 13, "+100", 1, true);
        } else if (state_.tareFlashSec > 0.0f) {
            fb.drawText(48, 13, "TARE OK", 1, true);
        } else if (state_.stallWarn) {
            fb.drawText(53, 13, "STALL!", 1, true);
        }

        if (state_.lowAltWarn) {
            // Blink at ~4Hz
            if ((static_cast<int>(state_.elapsedSec * 8.0f) & 1) == 0) {
                fb.drawText(48, 56, "PULL UP!", 1, true);
            }
        }

        if (in.demoMode) {
            fb.drawText(2, 57, "DEMO", 1, true);
        }
    }

    void spawnNextRing(bool initial) {
        if (initial) {
            state_.ringPos = m3d::Vec3(0.0f, 40.0f, 110.0f);
            state_.ringYawRad = 0.0f;
            return;
        }
        // Deterministic pseudo-random offset ahead of current flight path
        const uint32_t seed = static_cast<uint32_t>(state_.ringsHit + 1) * 2654435761u;
        const float lateralOffset = (static_cast<float>(static_cast<int>(seed % 11u)) - 5.0f) * 9.0f;
        const float targetAlt = 26.0f + static_cast<float>((seed >> 8) % 5u) * 14.0f;
        const float forwardDist = 145.0f;

        const m3d::Vec3 fwd = m3d::rotateYaw(m3d::Vec3(0.0f, 0.0f, 1.0f), state_.yawRad);
        const m3d::Vec3 right = m3d::rotateYaw(m3d::Vec3(1.0f, 0.0f, 0.0f), state_.yawRad);
        state_.ringPos = state_.pos + fwd * forwardDist + right * lateralOffset;
        state_.ringPos.y = targetAlt;
        state_.ringYawRad = state_.yawRad;
    }

    void snapCamera() {
        const m3d::Vec3 camFwd = m3d::localToWorld(
            m3d::Vec3(0.0f, 0.0f, 1.0f), 0.0f, state_.camPitchRad, state_.camYawRad);
        state_.camPos = state_.pos - camFwd * 15.5f + m3d::Vec3(0.0f, 2.8f, 0.0f);
    }
};
