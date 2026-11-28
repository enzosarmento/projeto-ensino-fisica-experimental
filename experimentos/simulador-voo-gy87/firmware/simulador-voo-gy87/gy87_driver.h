#pragma once

#include <Wire.h>
#include <stdint.h>
#include <math.h>
#include "config.h"
#include "math3d.h"

// ============================================================================
// GY-87 10-DOF Driver (MPU6050 + HMC5883L/QMC5883L + BMP180)
// Includes pure host-testable BMP180 compensation & Mahony quaternion AHRS.
// ============================================================================

struct Bmp180Calibration {
    int16_t  ac1 = 0;
    int16_t  ac2 = 0;
    int16_t  ac3 = 0;
    uint16_t ac4 = 0;
    uint16_t ac5 = 0;
    uint16_t ac6 = 0;
    int16_t  b1  = 0;
    int16_t  b2  = 0;
    int16_t  mb  = 0;
    int16_t  mc  = 0;
    int16_t  md  = 0;
};

// Bosch BMP180 datasheet temperature + pressure compensation
inline bool bmp180Compute(const Bmp180Calibration& cal,
                          int32_t ut, int32_t up, uint8_t oss,
                          float& outTempC, int32_t& outPressPa) {
    const int32_t x1t = ((ut - static_cast<int32_t>(cal.ac6)) * static_cast<int32_t>(cal.ac5)) >> 15;
    const int32_t denomT = x1t + static_cast<int32_t>(cal.md);
    if (denomT == 0) return false;
    const int32_t x2t = (static_cast<int32_t>(cal.mc) << 11) / denomT;
    const int32_t b5 = x1t + x2t;
    const int32_t t01 = (b5 + 8) >> 4;
    outTempC = static_cast<float>(t01) * 0.1f;

    const int32_t b6 = b5 - 4000;
    int32_t x1 = (static_cast<int32_t>(cal.b2) * ((b6 * b6) >> 12)) >> 11;
    int32_t x2 = (static_cast<int32_t>(cal.ac2) * b6) >> 11;
    int32_t x3 = x1 + x2;
    const int32_t b3 = (((static_cast<int32_t>(cal.ac1) * 4 + x3) << oss) + 2) >> 2;

    x1 = (static_cast<int32_t>(cal.ac3) * b6) >> 13;
    x2 = (static_cast<int32_t>(cal.b1) * ((b6 * b6) >> 12)) >> 16;
    x3 = ((x1 + x2) + 2) >> 2;
    const uint32_t b4 = (static_cast<uint32_t>(cal.ac4) * static_cast<uint32_t>(x3 + 32768)) >> 15;
    if (b4 == 0) return false;

    const int32_t upDiff = up - b3;
    const uint32_t b7 = static_cast<uint32_t>(upDiff) * static_cast<uint32_t>(50000 >> oss);
    int32_t p = 0;
    if (b7 < 0x80000000u) {
        p = static_cast<int32_t>((b7 * 2u) / b4);
    } else {
        p = static_cast<int32_t>((b7 / b4) * 2u);
    }

    x1 = (p >> 8) * (p >> 8);
    x1 = (x1 * 3038) >> 16;
    x2 = (-7357 * p) >> 16;
    p = p + ((x1 + x2 + 3791) >> 4);
    outPressPa = p;
    return true;
}

// ============================================================================
// Mahony 6-DOF Quaternion AHRS
// GY-87 body convention: +X forward, +Y left, +Z up
// ============================================================================
class MahonyFilter {
public:
    explicit MahonyFilter(float kp = 2.0f, float ki = 0.05f)
        : kp_(kp), ki_(ki) {
        reset();
    }

    void reset() {
        q_ = m3d::Quat(1.0f, 0.0f, 0.0f, 0.0f);
        qTare_ = m3d::Quat(1.0f, 0.0f, 0.0f, 0.0f);
        ix_ = iy_ = iz_ = 0.0f;
    }

    void update(float gx, float gy, float gz, float ax, float ay, float az, float dt) {
        if (dt <= 0.0f || dt > 0.25f) return;

        const float aNormSq = ax * ax + ay * ay + az * az;
        if (aNormSq > 1e-4f) {
            const float invA = 1.0f / sqrtf(aNormSq);
            ax *= invA;
            ay *= invA;
            az *= invA;

            // Predicted gravity (world +Z) in body frame: R(q)^T * [0, 0, 1]^T
            const float vx = 2.0f * (q_.x * q_.z - q_.w * q_.y);
            const float vy = 2.0f * (q_.w * q_.x + q_.y * q_.z);
            const float vz = q_.w * q_.w - q_.x * q_.x - q_.y * q_.y + q_.z * q_.z;

            // Error = a x v
            const float ex = ay * vz - az * vy;
            const float ey = az * vx - ax * vz;
            const float ez = ax * vy - ay * vx;

            if (ki_ > 0.0f) {
                ix_ = m3d::clampf(ix_ + ki_ * ex * dt, -0.5f, 0.5f);
                iy_ = m3d::clampf(iy_ + ki_ * ey * dt, -0.5f, 0.5f);
                iz_ = m3d::clampf(iz_ + ki_ * ez * dt, -0.5f, 0.5f);
                gx += ix_;
                gy += iy_;
                gz += iz_;
            }

            gx += kp_ * ex;
            gy += kp_ * ey;
            gz += kp_ * ez;
        }

        const float halfDt = 0.5f * dt;
        const float qw = q_.w;
        const float qx = q_.x;
        const float qy = q_.y;
        const float qz = q_.z;

        q_.w += (-qx * gx - qy * gy - qz * gz) * halfDt;
        q_.x += ( qw * gx + qy * gz - qz * gy) * halfDt;
        q_.y += ( qw * gy - qx * gz + qz * gx) * halfDt;
        q_.z += ( qw * gz + qx * gy - qy * gx) * halfDt;
        q_.normalize();
    }

    void setTare() {
        qTare_ = q_;
    }

    const m3d::Quat& quaternion() const { return q_; }

    // Relative Euler angles (rad):
    //   roll  > 0: bank right
    //   pitch > 0: nose up
    //   yaw   > 0: turn right
    void getRelativeEuler(float& outRollRad, float& outPitchRad, float& outYawRad) const {
        m3d::Quat r = qTare_.conjugate() * q_;
        r.normalize();

        const float sinr_cosp = 2.0f * (r.w * r.x + r.y * r.z);
        const float cosr_cosp = 1.0f - 2.0f * (r.x * r.x + r.y * r.y);
        outRollRad = atan2f(sinr_cosp, cosr_cosp);

        const float sinp = m3d::clampf(2.0f * (r.w * r.y - r.z * r.x), -1.0f, 1.0f);
        outPitchRad = -asinf(sinp);

        const float siny_cosp = 2.0f * (r.w * r.z + r.x * r.y);
        const float cosy_cosp = 1.0f - 2.0f * (r.y * r.y + r.z * r.z);
        outYawRad = -atan2f(siny_cosp, cosy_cosp);
    }

private:
    float kp_;
    float ki_;
    m3d::Quat q_;
    m3d::Quat qTare_;
    float ix_ = 0.0f;
    float iy_ = 0.0f;
    float iz_ = 0.0f;
};

// ============================================================================
// GY-87 Hardware I2C Driver
// ============================================================================
enum class MagType : uint8_t {
    NONE = 0,
    HMC5883L = 1,
    QMC5883L = 2
};

struct Gy87State {
    bool mpuOk = false;
    bool bmpOk = false;
    MagType magType = MagType::NONE;

    float rollRad  = 0.0f;
    float pitchRad = 0.0f;
    float yawRad   = 0.0f;

    float gyroRatePitch = 0.0f;
    float gyroRateRoll  = 0.0f;
    float gyroRateYaw   = 0.0f;

    float compassDeg  = 0.0f;
    float tempC       = 25.0f;
    int32_t pressPa   = 101325;
    float baroRelAltM = 0.0f;
};

class Gy87Sensor {
public:
    bool begin(TwoWire& wire) {
        wire_ = &wire;
        state_ = Gy87State();
        filter_.reset();
        gxBias_ = gyBias_ = gzBias_ = 0.0f;
        baroBaseAltM_ = 0.0f;
        baroHasBase_ = false;

        state_.mpuOk = initMpu6050();
        if (state_.mpuOk) {
            state_.magType = detectAndInitMag();
        }
        state_.bmpOk = initBmp180();
        return state_.mpuOk;
    }

    void calibrate(uint16_t samples = 120) {
        if (!state_.mpuOk || !wire_) return;

        double sumGx = 0.0;
        double sumGy = 0.0;
        double sumGz = 0.0;
        float lastAx = 0.0f, lastAy = 0.0f, lastAz = 1.0f;
        uint16_t good = 0;

        for (uint16_t i = 0; i < samples; ++i) {
            int16_t rawAx, rawAy, rawAz, rawGx, rawGy, rawGz;
            if (readMpuRaw(rawAx, rawAy, rawAz, rawGx, rawGy, rawGz)) {
                sumGx += static_cast<double>(rawGx);
                sumGy += static_cast<double>(rawGy);
                sumGz += static_cast<double>(rawGz);
                lastAx = static_cast<float>(rawAx) / ACC_LSB_PER_G;
                lastAy = static_cast<float>(rawAy) / ACC_LSB_PER_G;
                lastAz = static_cast<float>(rawAz) / ACC_LSB_PER_G;
                ++good;
            }
            delay(5);
        }

        if (good > 0) {
            gxBias_ = static_cast<float>(sumGx / good) / GYRO_LSB_PER_DPS * m3d::DEG2RAD;
            gyBias_ = static_cast<float>(sumGy / good) / GYRO_LSB_PER_DPS * m3d::DEG2RAD;
            gzBias_ = static_cast<float>(sumGz / good) / GYRO_LSB_PER_DPS * m3d::DEG2RAD;
        }

        // Fast convergence of initial gravity alignment
        filter_.reset();
        for (int i = 0; i < 80; ++i) {
            filter_.update(0.0f, 0.0f, 0.0f, lastAx, lastAy, lastAz, 0.02f);
        }
        filter_.setTare();
        baroHasBase_ = false;
        applyEulerOutputs();
    }

    void tare() {
        filter_.setTare();
        baroHasBase_ = false;
        applyEulerOutputs();
    }

    void update(float dt, uint32_t nowMs) {
        if (!wire_) return;

        if (state_.mpuOk) {
            int16_t rawAx, rawAy, rawAz, rawGx, rawGy, rawGz;
            if (readMpuRaw(rawAx, rawAy, rawAz, rawGx, rawGy, rawGz)) {
                const float ax = static_cast<float>(rawAx) / ACC_LSB_PER_G;
                const float ay = static_cast<float>(rawAy) / ACC_LSB_PER_G;
                const float az = static_cast<float>(rawAz) / ACC_LSB_PER_G;

                const float gx = static_cast<float>(rawGx) / GYRO_LSB_PER_DPS * m3d::DEG2RAD - gxBias_;
                const float gy = static_cast<float>(rawGy) / GYRO_LSB_PER_DPS * m3d::DEG2RAD - gyBias_;
                const float gz = static_cast<float>(rawGz) / GYRO_LSB_PER_DPS * m3d::DEG2RAD - gzBias_;

                filter_.update(gx, gy, gz, ax, ay, az, dt);
                applyEulerOutputs();
                state_.gyroRateRoll  = gx;
                state_.gyroRatePitch = -gy;
                state_.gyroRateYaw   = -gz;
            }
        }

        if (state_.magType != MagType::NONE && (nowMs - lastMagMs_ >= 40)) {
            lastMagMs_ = nowMs;
            updateMag();
        }

        if (state_.bmpOk) {
            updateBmpNonBlocking(nowMs);
        }
    }

    const Gy87State& state() const { return state_; }

private:
    static constexpr uint8_t MPU_ADDR = 0x68;
    static constexpr uint8_t HMC_ADDR = 0x1E;
    static constexpr uint8_t QMC_ADDR = 0x0D;
    static constexpr uint8_t BMP_ADDR = 0x77;

    static constexpr float ACC_LSB_PER_G    = 8192.0f; // +/-4g
    static constexpr float GYRO_LSB_PER_DPS = 65.5f;   // +/-500 dps
    static constexpr uint8_t BMP_OSS        = 1;

    TwoWire* wire_ = nullptr;
    MahonyFilter filter_{2.0f, 0.05f};
    Gy87State state_;
    Bmp180Calibration bmpCal_;

    float gxBias_ = 0.0f;
    float gyBias_ = 0.0f;
    float gzBias_ = 0.0f;

    uint32_t lastMagMs_ = 0;

    enum class BmpPhase : uint8_t {
        IDLE = 0,
        WAIT_TEMP = 1,
        WAIT_PRESS = 2
    };
    BmpPhase bmpPhase_ = BmpPhase::IDLE;
    uint32_t bmpTimerMs_ = 0;
    int32_t bmpRawUt_ = 0;
    float baroBaseAltM_ = 0.0f;
    bool baroHasBase_ = false;

    void applyEulerOutputs() {
        float r = 0.0f, p = 0.0f, y = 0.0f;
        filter_.getRelativeEuler(r, p, y);
#if GY87_SWAP_PITCH_ROLL
        float tmp = r;
        r = p;
        p = tmp;
#endif
#if GY87_INVERT_PITCH
        p = -p;
#endif
#if GY87_INVERT_ROLL
        r = -r;
#endif
#if GY87_INVERT_YAW
        y = -y;
#endif
        state_.rollRad  = r;
        state_.pitchRad = p;
        state_.yawRad   = y;
    }

    bool writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
        wire_->beginTransmission(addr);
        wire_->write(reg);
        wire_->write(val);
        return wire_->endTransmission() == 0;
    }

    bool readRegs(uint8_t addr, uint8_t startReg, uint8_t count, uint8_t* out) {
        wire_->beginTransmission(addr);
        wire_->write(startReg);
        if (wire_->endTransmission(false) != 0) return false;
        uint8_t got = wire_->requestFrom(addr, count);
        if (got != count) return false;
        for (uint8_t i = 0; i < count; ++i) {
            out[i] = static_cast<uint8_t>(wire_->read());
        }
        return true;
    }

    bool initMpu6050() {
        uint8_t who = 0;
        if (!readRegs(MPU_ADDR, 0x75, 1, &who)) return false;
        if (who != 0x68 && who != 0x72 && who != 0x98) return false;

        if (!writeReg(MPU_ADDR, 0x6B, 0x01)) return false; // PWR_MGMT_1: PLL X gyro
        delay(20);
        writeReg(MPU_ADDR, 0x19, 0x04); // SMPLRT_DIV = 4 -> 200Hz
        writeReg(MPU_ADDR, 0x1A, 0x03); // CONFIG DLPF ~44Hz
        writeReg(MPU_ADDR, 0x1B, 0x08); // GYRO_CONFIG +/-500 dps
        writeReg(MPU_ADDR, 0x1C, 0x08); // ACCEL_CONFIG +/-4g
        writeReg(MPU_ADDR, 0x6A, 0x00); // USER_CTRL: disable I2C master
        writeReg(MPU_ADDR, 0x37, 0x02); // INT_PIN_CFG: enable I2C_BYPASS_EN for magnetometer
        return true;
    }

    bool readMpuRaw(int16_t& ax, int16_t& ay, int16_t& az,
                    int16_t& gx, int16_t& gy, int16_t& gz) {
        uint8_t buf[14];
        if (!readRegs(MPU_ADDR, 0x3B, 14, buf)) return false;
        ax = static_cast<int16_t>((buf[0] << 8) | buf[1]);
        ay = static_cast<int16_t>((buf[2] << 8) | buf[3]);
        az = static_cast<int16_t>((buf[4] << 8) | buf[5]);
        gx = static_cast<int16_t>((buf[8] << 8) | buf[9]);
        gy = static_cast<int16_t>((buf[10] << 8) | buf[11]);
        gz = static_cast<int16_t>((buf[12] << 8) | buf[13]);
        return true;
    }

    MagType detectAndInitMag() {
        uint8_t id[3] = {0, 0, 0};
        if (readRegs(HMC_ADDR, 0x0A, 3, id) && id[0] == 'H' && id[1] == '4' && id[2] == '3') {
            writeReg(HMC_ADDR, 0x00, 0x70); // 8-avg, 15Hz
            writeReg(HMC_ADDR, 0x01, 0x20); // Gain 1.3 Ga
            writeReg(HMC_ADDR, 0x02, 0x00); // Continuous measurement
            return MagType::HMC5883L;
        }
        uint8_t qid = 0;
        if (readRegs(QMC_ADDR, 0x0D, 1, &qid) && qid == 0xFF) {
            writeReg(QMC_ADDR, 0x0B, 0x01); // Set/Reset period
            writeReg(QMC_ADDR, 0x09, 0x1D); // Continuous, 200Hz, 8G, OSR 512
            return MagType::QMC5883L;
        }
        return MagType::NONE;
    }

    void updateMag() {
        float mx = 0.0f, my = 0.0f, mz = 0.0f;
        uint8_t buf[6];
        if (state_.magType == MagType::HMC5883L) {
            if (!readRegs(HMC_ADDR, 0x03, 6, buf)) return;
            // HMC5883L register order is X, Z, Y (big-endian)
            mx = static_cast<float>(static_cast<int16_t>((buf[0] << 8) | buf[1]));
            mz = static_cast<float>(static_cast<int16_t>((buf[2] << 8) | buf[3]));
            my = static_cast<float>(static_cast<int16_t>((buf[4] << 8) | buf[5]));
        } else if (state_.magType == MagType::QMC5883L) {
            if (!readRegs(QMC_ADDR, 0x00, 6, buf)) return;
            // QMC5883L register order is X, Y, Z (little-endian)
            mx = static_cast<float>(static_cast<int16_t>((buf[1] << 8) | buf[0]));
            my = static_cast<float>(static_cast<int16_t>((buf[3] << 8) | buf[2]));
            mz = static_cast<float>(static_cast<int16_t>((buf[5] << 8) | buf[4]));
        } else {
            return;
        }

        // Tilt-compensated compass heading
        const float cp = cosf(state_.pitchRad);
        const float sp = sinf(state_.pitchRad);
        const float cr = cosf(state_.rollRad);
        const float sr = sinf(state_.rollRad);
        const float xh = mx * cp + my * sr * sp + mz * cr * sp;
        const float yh = my * cr - mz * sr;
        const float hdg = atan2f(-yh, xh) * m3d::RAD2DEG;
        state_.compassDeg = m3d::wrapDeg360(hdg);
    }

    bool initBmp180() {
        uint8_t chipId = 0;
        if (!readRegs(BMP_ADDR, 0xD0, 1, &chipId) || chipId != 0x55) return false;

        uint8_t calBuf[22];
        if (!readRegs(BMP_ADDR, 0xAA, 22, calBuf)) return false;

        auto s16 = [&](int idx) -> int16_t {
            return static_cast<int16_t>((calBuf[idx] << 8) | calBuf[idx + 1]);
        };
        auto u16 = [&](int idx) -> uint16_t {
            return static_cast<uint16_t>((calBuf[idx] << 8) | calBuf[idx + 1]);
        };

        bmpCal_.ac1 = s16(0);
        bmpCal_.ac2 = s16(2);
        bmpCal_.ac3 = s16(4);
        bmpCal_.ac4 = u16(6);
        bmpCal_.ac5 = u16(8);
        bmpCal_.ac6 = u16(10);
        bmpCal_.b1  = s16(12);
        bmpCal_.b2  = s16(14);
        bmpCal_.mb  = s16(16);
        bmpCal_.mc  = s16(18);
        bmpCal_.md  = s16(20);

        // One blocking baseline read during setup only
        if (writeReg(BMP_ADDR, 0xF4, 0x2E)) {
            delay(5);
            uint8_t tbuf[2];
            if (readRegs(BMP_ADDR, 0xF6, 2, tbuf)) {
                bmpRawUt_ = static_cast<int32_t>((tbuf[0] << 8) | tbuf[1]);
                if (writeReg(BMP_ADDR, 0xF4, static_cast<uint8_t>(0x34 + (BMP_OSS << 6)))) {
                    delay(8);
                    uint8_t pbuf[3];
                    if (readRegs(BMP_ADDR, 0xF6, 3, pbuf)) {
                        const int32_t up = ((static_cast<int32_t>(pbuf[0]) << 16) |
                                            (static_cast<int32_t>(pbuf[1]) << 8) |
                                             static_cast<int32_t>(pbuf[2])) >> (8 - BMP_OSS);
                        float tc = 0.0f;
                        int32_t pa = 0;
                        if (bmp180Compute(bmpCal_, bmpRawUt_, up, BMP_OSS, tc, pa)) {
                            state_.tempC = tc;
                            state_.pressPa = pa;
                            baroBaseAltM_ = pressToAlt(pa);
                            baroHasBase_ = true;
                        }
                    }
                }
            }
        }

        bmpPhase_ = BmpPhase::IDLE;
        bmpTimerMs_ = millis();
        return true;
    }

    void updateBmpNonBlocking(uint32_t nowMs) {
        switch (bmpPhase_) {
            case BmpPhase::IDLE:
                if (nowMs - bmpTimerMs_ >= 250) {
                    if (writeReg(BMP_ADDR, 0xF4, 0x2E)) {
                        bmpPhase_ = BmpPhase::WAIT_TEMP;
                        bmpTimerMs_ = nowMs;
                    }
                }
                break;

            case BmpPhase::WAIT_TEMP:
                if (nowMs - bmpTimerMs_ >= 5) {
                    uint8_t tbuf[2];
                    if (readRegs(BMP_ADDR, 0xF6, 2, tbuf)) {
                        bmpRawUt_ = static_cast<int32_t>((tbuf[0] << 8) | tbuf[1]);
                        if (writeReg(BMP_ADDR, 0xF4, static_cast<uint8_t>(0x34 + (BMP_OSS << 6)))) {
                            bmpPhase_ = BmpPhase::WAIT_PRESS;
                            bmpTimerMs_ = nowMs;
                            break;
                        }
                    }
                    bmpPhase_ = BmpPhase::IDLE;
                    bmpTimerMs_ = nowMs;
                }
                break;

            case BmpPhase::WAIT_PRESS:
                if (nowMs - bmpTimerMs_ >= 8) {
                    uint8_t pbuf[3];
                    if (readRegs(BMP_ADDR, 0xF6, 3, pbuf)) {
                        const int32_t up = ((static_cast<int32_t>(pbuf[0]) << 16) |
                                            (static_cast<int32_t>(pbuf[1]) << 8) |
                                             static_cast<int32_t>(pbuf[2])) >> (8 - BMP_OSS);
                        float tc = 0.0f;
                        int32_t pa = 0;
                        if (bmp180Compute(bmpCal_, bmpRawUt_, up, BMP_OSS, tc, pa)) {
                            state_.tempC = tc;
                            state_.pressPa = pa;
                            const float absAlt = pressToAlt(pa);
                            if (!baroHasBase_) {
                                baroBaseAltM_ = absAlt;
                                baroHasBase_ = true;
                            }
                            state_.baroRelAltM = absAlt - baroBaseAltM_;
                        }
                    }
                    bmpPhase_ = BmpPhase::IDLE;
                    bmpTimerMs_ = nowMs;
                }
                break;
        }
    }

    static float pressToAlt(int32_t pressPa) {
        if (pressPa <= 0) return 0.0f;
        return 44330.0f * (1.0f - powf(static_cast<float>(pressPa) / 101325.0f, 0.190295f));
    }
};
