#include "imu.h"
#include <Wire.h>
#include <math.h>
#include <driver/gpio.h>

#define SDA_PIN  18
#define SCL_PIN  20

// MPU6050 registers
#define REG_SMPLRT_DIV   0x19
#define REG_CONFIG       0x1A
#define REG_GYRO_CONFIG  0x1B
#define REG_ACCEL_CONFIG 0x1C
#define REG_ACCEL_CFG2   0x1D
#define REG_PWR_MGMT_1   0x6B
#define REG_ACCEL_XOUT_H 0x3B
#define REG_WHO_AM_I     0x75

static uint8_t _addr        = 0x68;
static bool    _ready        = false;
static float   _shock_thresh = 2.0f;
static bool    _shock_flag   = false;
static float   _mag_ema      = 1.0f;
static float   _accel_lsb_g  = 16384.0f; // default +/-2g
static float   _gyro_lsb_dps = 131.0f;   // default +/-250 dps

// ── Mahony AHRS ─────────────────────────────────────────────────────────────
#define MAHONY_KP 0.5f
#define MAHONY_KI 0.0f
static float    _q0=1,_q1=0,_q2=0,_q3=0;
static float    _eIx=0,_eIy=0,_eIz=0;
static uint32_t _last_ahrs_us = 0;
// Last corrected accel (Z-flipped) used by imu_reset_ahrs()
static float    _last_ax=0,_last_ay=0,_last_az=-1;

static bool write_reg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(_addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

static void _mahony_update(float ax, float ay, float az,
                            float gx, float gy, float gz) {
    gx *= 0.017453293f; gy *= 0.017453293f; gz *= 0.017453293f;
    uint32_t now_us = micros();
    float dt = (now_us - _last_ahrs_us) * 1e-6f;
    if (dt > 0.1f || dt <= 0.0f) dt = 0.001f;
    _last_ahrs_us = now_us;
    float norm = sqrtf(ax*ax + ay*ay + az*az);
    if (norm < 0.001f) return;
    ax /= norm; ay /= norm; az /= norm;
    float vx = 2.0f*(_q1*_q3 - _q0*_q2);
    float vy = 2.0f*(_q0*_q1 + _q2*_q3);
    float vz = _q0*_q0 - _q1*_q1 - _q2*_q2 + _q3*_q3;
    float ex = ay*vz - az*vy;
    float ey = az*vx - ax*vz;
    float ez = ax*vy - ay*vx;
    _eIx += ex * MAHONY_KI * dt;
    _eIy += ey * MAHONY_KI * dt;
    _eIz += ez * MAHONY_KI * dt;
    gx += MAHONY_KP*ex + _eIx;
    gy += MAHONY_KP*ey + _eIy;
    gz += MAHONY_KP*ez + _eIz;
    float qa=_q0, qb=_q1, qc=_q2;
    _q0 += (-qb*gx - qc*gy - _q3*gz) * (0.5f*dt);
    _q1 += ( qa*gx + qc*gz - _q3*gy) * (0.5f*dt);
    _q2 += ( qa*gy - qb*gz + _q3*gx) * (0.5f*dt);
    _q3 += ( qa*gz + qb*gy - qc*gx)  * (0.5f*dt);
    norm = sqrtf(_q0*_q0+_q1*_q1+_q2*_q2+_q3*_q3);
    _q0/=norm; _q1/=norm; _q2/=norm; _q3/=norm;
}

// ─────────────────────────────────────────────────────────────────────────────

static bool _try_configure() {
    const uint8_t candidates[] = {0x68, 0x69};
    for (int i = 0; i < 2; i++) {
        _addr = candidates[i];
        Wire.beginTransmission(_addr);
        if (Wire.endTransmission() == 0) {
            bool ok = true;
            ok &= write_reg(REG_PWR_MGMT_1, 0x00);
            ok &= write_reg(REG_SMPLRT_DIV, 0x00);
            ok &= write_reg(REG_CONFIG,      0x00);
            ok &= write_reg(REG_GYRO_CONFIG, 0x18);
            ok &= write_reg(REG_ACCEL_CONFIG,0x18);
            ok &= write_reg(REG_ACCEL_CFG2,  0x00);
            delay(10);
            _accel_lsb_g  = 2048.0f; // +/-16g
            _gyro_lsb_dps = 16.4f;   // +/-2000 dps
            Serial.printf("[IMU] found at 0x%02X (%s)\n", _addr, ok ? "configured" : "config-warn");
            _ready = true;
            return true;
        }
    }
    return false;
}

static void _bus_recover() {
    // Detach ESP32 I2C peripheral from GPIO matrix, then bit-bang 9 SCL pulses
    // to release any slave holding the bus, then issue a STOP condition.
    Wire.end();
    delay(5);
    gpio_reset_pin((gpio_num_t)SCL_PIN);
    gpio_reset_pin((gpio_num_t)SDA_PIN);
    delay(10);
    pinMode(SCL_PIN, OUTPUT);
    pinMode(SDA_PIN, INPUT_PULLUP);
    for (int i = 0; i < 9; i++) {
        digitalWrite(SCL_PIN, HIGH); delayMicroseconds(10);
        digitalWrite(SCL_PIN, LOW);  delayMicroseconds(10);
    }
    digitalWrite(SCL_PIN, HIGH); delayMicroseconds(10);
    pinMode(SDA_PIN, OUTPUT);
    digitalWrite(SDA_PIN, LOW);  delayMicroseconds(10);
    digitalWrite(SDA_PIN, HIGH); delayMicroseconds(10);
    pinMode(SCL_PIN, INPUT);
    pinMode(SDA_PIN, INPUT);
    delay(50);
}

bool imu_init() {
    _bus_recover();
    for (int attempt = 0; attempt < 5; attempt++) {
        Wire.begin(SDA_PIN, SCL_PIN);
        Wire.setClock(400000);
        delay(20);
        if (_try_configure()) return true;
        Wire.end();
        delay(100);
    }
    Serial.println("[IMU] not found at 0x68 or 0x69");
    return false;
}

ImuData imu_read() {
    ImuData d = {};

    // If not ready, attempt a full re-init once per second
    if (!_ready) {
        static uint32_t last_reinit = 0;
        uint32_t now = millis();
        if (now - last_reinit > 1000) {
            last_reinit = now;
            // Lightweight re-init — no bus recovery (avoids blocking delays)
            Wire.end();
            delay(5);
            Wire.begin(SDA_PIN, SCL_PIN);
            Wire.setClock(400000);
            _try_configure();
        }
        return d;
    }

    Wire.beginTransmission(_addr);
    Wire.write(REG_ACCEL_XOUT_H);
    uint8_t err = Wire.endTransmission(false);
    if (err != 0) {
        while (Wire.available()) Wire.read();
        _ready = false;
        return d;
    }
    Wire.requestFrom(_addr, (uint8_t)14);

    if (Wire.available() < 14) {
        while (Wire.available()) Wire.read();
        _ready = false;
        return d;
    }

    int16_t ax = (Wire.read() << 8) | Wire.read();
    int16_t ay = (Wire.read() << 8) | Wire.read();
    int16_t az = (Wire.read() << 8) | Wire.read();
    Wire.read(); Wire.read();   // temperature (skip)
    int16_t gx = (Wire.read() << 8) | Wire.read();
    int16_t gy = (Wire.read() << 8) | Wire.read();
    int16_t gz = (Wire.read() << 8) | Wire.read();

    d.ax = ax / _accel_lsb_g;
    d.ay = ay / _accel_lsb_g;
    d.az = az / _accel_lsb_g;
    d.gx = gx / _gyro_lsb_dps;
    d.gy = gy / _gyro_lsb_dps;
    d.gz = gz / _gyro_lsb_dps;
    d.valid = true;

    float mag = sqrtf(d.ax*d.ax + d.ay*d.ay + d.az*d.az);
    float dyn = fabsf(mag - _mag_ema);
    _mag_ema = _mag_ema * 0.90f + mag * 0.10f;

    // Detect hard impacts and also short spikes relative to baseline.
    float dyn_thresh = (_shock_thresh > 1.0f)
                     ? (_shock_thresh - 1.0f) * 0.70f
                     : 0.35f;
    if (mag > _shock_thresh || dyn > dyn_thresh) _shock_flag = true;

    // Face-down: swap Y/Z slots and fix X sign to match display axes
    _last_ax = d.ax; _last_ay = -d.az; _last_az = d.ay;
    _mahony_update(d.ax, -d.az, d.ay, d.gx, -d.gz, d.gy);
    return d;
}

bool imu_had_shock() {
    bool s      = _shock_flag;
    _shock_flag = false;
    return s;
}

void imu_set_shock_threshold(float g) {
    _shock_thresh = g;
}

void imu_get_rpy(float *roll, float *pitch, float *yaw) {
    float sp = 2.0f*(_q0*_q2 - _q3*_q1);
    if (sp > 1.0f) sp = 1.0f; if (sp < -1.0f) sp = -1.0f;
    *roll  = atan2f(2.0f*(_q0*_q1 + _q2*_q3),
                   1.0f - 2.0f*(_q1*_q1 + _q2*_q2)) * 57.29578f;
    *pitch = asinf(sp) * 57.29578f;
    *yaw   = atan2f(2.0f*(_q0*_q3 + _q1*_q2),
                   1.0f - 2.0f*(_q2*_q2 + _q3*_q3)) * 57.29578f;
}

void imu_get_quat(float *qw, float *qx, float *qy, float *qz) {
    *qw = _q0; *qx = _q1; *qy = _q2; *qz = _q3;
}

void imu_reset_ahrs() {
    // Initialize quat from current gravity vector (yaw=0) so there's no
    // re-convergence delay after reset.
    float ax = _last_ax, ay = _last_ay, az = _last_az;
    float norm = sqrtf(ax*ax + ay*ay + az*az);
    if (norm < 0.001f) {
        _q0=1; _q1=0; _q2=0; _q3=0;
    } else {
        ax/=norm; ay/=norm; az/=norm;
        float roll  = atan2f(ay, az);
        float pitch = atan2f(-ax, sqrtf(ay*ay + az*az));
        float cr2=cosf(roll*0.5f),  sr2=sinf(roll*0.5f);
        float cp2=cosf(pitch*0.5f), sp2=sinf(pitch*0.5f);
        // q = q_pitch * q_roll, yaw = 0
        _q0 = cp2*cr2; _q1 = cp2*sr2; _q2 = sp2*cr2; _q3 = -sp2*sr2;
    }
    _eIx=0; _eIy=0; _eIz=0;
    _last_ahrs_us = micros();
}
