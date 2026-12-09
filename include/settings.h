#pragma once
#include <Arduino.h>

struct Settings {
    uint8_t backlight;           // 0-100  (passed to Set_Backlight)
    uint8_t led_r, led_g, led_b; // LED color
    uint8_t bg_r,  bg_g,  bg_b;  // LCD background color
    float   shock_threshold;     // g, default 1.8
    int8_t  utc_offset_h;        // hours offset from UTC, default 0
    char    weather_city[32];    // e.g. "Rome"
    char    weather_api_key[64]; // OpenWeatherMap API key
};

extern Settings          g_settings;
extern volatile bool     g_settings_dirty; // set by wifi_manager, consumed by main

void settings_load();   // load from NVS (fills defaults if not present)
void settings_save();   // persist to NVS
void settings_reset();  // clear the NVS namespace and reload defaults
