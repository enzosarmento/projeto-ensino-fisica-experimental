#pragma once

#include <math.h>

namespace m3d {

constexpr float PI_F      = 3.14159265358979323846f;
constexpr float TWO_PI_F  = 6.28318530717958647692f;
constexpr float HALF_PI_F = 1.57079632679489661923f;
constexpr float DEG2RAD   = PI_F / 180.0f;
constexpr float RAD2DEG   = 180.0f / PI_F;

inline float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float wrapAngleRad(float a) {
    while (a > PI_F)  a -= TWO_PI_F;
    while (a < -PI_F) a += TWO_PI_F;
    return a;
}

inline float wrapDeg360(float d) {
    d = fmodf(d, 360.0f);
    if (d < 0.0f) d += 360.0f;
    return d;
}

struct Vec3 {
    float x;
    float y;
    float z;

    Vec3() : x(0.0f), y(0.0f), z(0.0f) {}
    Vec3(float vx, float vy, float vz) : x(vx), y(vy), z(vz) {}

    Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }

    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }

    Vec3 cross(const Vec3& o) const {
        return Vec3(
            y * o.z - z * o.y,
            z * o.x - x * o.z,
            x * o.y - y * o.x
        );
    }

    float lenSq() const { return x * x + y * y + z * z; }
    float len() const { return sqrtf(lenSq()); }

    Vec3 normalized() const {
        float l = len();
        if (l < 1e-6f) return Vec3(0.0f, 0.0f, 0.0f);
        float inv = 1.0f / l;
        return Vec3(x * inv, y * inv, z * inv);
    }
};

struct Quat {
    float w;
    float x;
    float y;
    float z;

    Quat() : w(1.0f), x(0.0f), y(0.0f), z(0.0f) {}
    Quat(float qw, float qx, float qy, float qz) : w(qw), x(qx), y(qy), z(qz) {}

    Quat conjugate() const { return Quat(w, -x, -y, -z); }

    Quat operator*(const Quat& o) const {
        return Quat(
            w * o.w - x * o.x - y * o.y - z * o.z,
            w * o.x + x * o.w + y * o.z - z * o.y,
            w * o.y - x * o.z + y * o.w + z * o.x,
            w * o.z + x * o.y - y * o.x + z * o.w
        );
    }

    void normalize() {
        float n = sqrtf(w * w + x * x + y * y + z * z);
        if (n < 1e-6f) {
            w = 1.0f; x = 0.0f; y = 0.0f; z = 0.0f;
            return;
        }
        float inv = 1.0f / n;
        w *= inv;
        x *= inv;
        y *= inv;
        z *= inv;
    }
};

// ============================================================================
// Coordinate convention:
//   World / Camera: +X right, +Y up (altitude), +Z forward (depth)
//   Aircraft local: +X right wing, +Y up (tail fin), +Z forward (nose)
// ============================================================================

// Roll > 0 banks right (+X tilts toward -Y)
inline Vec3 rotateRoll(const Vec3& v, float r) {
    float c = cosf(r);
    float s = sinf(r);
    return Vec3(v.x * c + v.y * s, -v.x * s + v.y * c, v.z);
}

// Pitch > 0 raises nose (+Z tilts toward +Y)
inline Vec3 rotatePitch(const Vec3& v, float p) {
    float c = cosf(p);
    float s = sinf(p);
    return Vec3(v.x, v.y * c + v.z * s, -v.y * s + v.z * c);
}

// Yaw > 0 turns right (+Z turns toward +X)
inline Vec3 rotateYaw(const Vec3& v, float y) {
    float c = cosf(y);
    float s = sinf(y);
    return Vec3(v.x * c + v.z * s, v.y, -v.x * s + v.z * c);
}

// Local -> World: Roll -> Pitch -> Yaw
inline Vec3 localToWorld(const Vec3& v, float roll, float pitch, float yaw) {
    return rotateYaw(rotatePitch(rotateRoll(v, roll), pitch), yaw);
}

// World -> Camera: Translate (-camPos), then Yaw(-camYaw) -> Pitch(-camPitch) -> Roll(-camRoll)
inline Vec3 worldToCamera(const Vec3& v, const Vec3& camPos,
                          float camRoll, float camPitch, float camYaw) {
    Vec3 d = v - camPos;
    return rotateRoll(rotatePitch(rotateYaw(d, -camYaw), -camPitch), -camRoll);
}

// Clip a 3D line segment in camera space against the near plane z >= zNear.
// Must be called BEFORE perspective projection to avoid divide-by-zero and inverted lines.
inline bool clipSegmentNearZ(Vec3& a, Vec3& b, float zNear) {
    bool aIn = (a.z >= zNear);
    bool bIn = (b.z >= zNear);
    if (!aIn && !bIn) return false;
    if (aIn && bIn) return true;

    float dz = b.z - a.z;
    if (fabsf(dz) < 1e-6f) return false;
    float t = (zNear - a.z) / dz;
    Vec3 hit = a + (b - a) * t;
    hit.z = zNear;
    if (!aIn) {
        a = hit;
    } else {
        b = hit;
    }
    return true;
}

// Project a camera-space point (with p.z > 0) into 2D screen coordinates
inline void projectPoint(const Vec3& p, float focalLen, float cx, float cy,
                         int& outX, int& outY) {
    float invZ = 1.0f / p.z;
    float sx = cx + (p.x * focalLen) * invZ;
    float sy = cy - (p.y * focalLen) * invZ;
    outX = static_cast<int>(lroundf(clampf(sx, -16384.0f, 16384.0f)));
    outY = static_cast<int>(lroundf(clampf(sy, -16384.0f, 16384.0f)));
}

} // namespace m3d
