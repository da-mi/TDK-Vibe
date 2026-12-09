#pragma once
#include <Arduino.h>

void clock_init_ntp(int8_t utc_offset_h);
void clock_show();
void clock_loop(float ax, float ay, float az);
void clock_refresh_settings();
