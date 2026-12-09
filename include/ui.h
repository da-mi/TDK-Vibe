#pragma once
#include <Arduino.h>
#include <lvgl.h>

void ui_init();
void ui_show_status_screen();
void ui_update_status(const char *mode, const char *ssid, const char *ip);
void ui_update_color(uint8_t r, uint8_t g, uint8_t b);          // LED color label
void ui_set_bg_color(uint8_t r, uint8_t g, uint8_t b);           // screen background
void ui_update_imu(float ax, float ay, float az, float gx, float gy, float gz);
