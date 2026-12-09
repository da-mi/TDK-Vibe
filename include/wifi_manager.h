#pragma once
#include <Arduino.h>

#define WIFI_AP_SSID            "TDK-Vibe-Setup"
#define WIFI_CONNECT_TIMEOUT_MS  15000

enum WifiState { WS_AP_MODE, WS_CONNECTING, WS_CONNECTED };

typedef void (*ColorCallback)(uint8_t r, uint8_t g, uint8_t b);

void      wifi_manager_init(ColorCallback cb);
void      wifi_manager_loop();
void      wifi_manager_print_status();
void      wifi_manager_factory_reset(); // clear all NVS data and reboot

// Call from main loop to expose latest IMU sample on the /api/imu endpoint
void      wifi_manager_set_imu(float ax, float ay, float az,
                                float gx, float gy, float gz,
                                bool  shock);
// Send latest Mahony roll/pitch/yaw (degrees) to the web orientation display
void      wifi_manager_set_rpy(float roll, float pitch, float yaw);
// Send underlying quaternion for smooth CSS 3D rendering (no gimbal flip)
void      wifi_manager_set_quat(float qw, float qx, float qy, float qz);

WifiState wifi_manager_state();
String    wifi_manager_ssid();
String    wifi_manager_ip();
uint8_t   wifi_manager_r();
uint8_t   wifi_manager_g();
uint8_t   wifi_manager_b();
