#pragma once
#include <Arduino.h>

struct ImuData {
    // Raw accelerometer in g (includes gravity — ~1 g on one axis at rest).
    // Configured for +/-16 g full-scale in imu_init().
    float ax, ay, az;
    float gx, gy, gz;  // gyroscope in dps, configured for +/-2000 dps
    bool  valid;
};

// Initialize MPU6050. Call once in setup().
bool    imu_init();

// Read one raw accel+gyro sample. Always returns a fresh sample (valid=true)
// once the sensor is ready. Also updates the internal shock flag if total
// acceleration magnitude exceeds the stored threshold.
ImuData imu_read();

// Returns true (and clears the flag) if the most recent imu_read() sample
// exceeded the shock threshold.
bool    imu_had_shock();

// Update the shock threshold used inside imu_read(). Default: 2.0 g.
// Raw accel includes gravity (~1 g), so at rest the magnitude is ~1 g;
// a threshold of 2.0 g means a real impact must push total above 2 g.
void    imu_set_shock_threshold(float g);

// Get roll/pitch/yaw in degrees from the Mahony AHRS filter.
// Updated continuously inside imu_read(). Yaw drifts without magnetometer.
void    imu_get_rpy(float *roll, float *pitch, float *yaw);

// Get underlying quaternion (w,x,y,z) — no gimbal lock, use for 3D rendering.
void    imu_get_quat(float *qw, float *qx, float *qy, float *qz);

// Reset the AHRS filter back to identity (no rotation).
void    imu_reset_ahrs();
