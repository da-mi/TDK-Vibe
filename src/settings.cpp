#include "settings.h"
#include <Preferences.h>

Settings         g_settings;
volatile bool    g_settings_dirty = false;

static const char *NS = "tdkvibe";

void settings_load() {
    Preferences p;
    p.begin(NS, true);
    g_settings.backlight        = p.getUChar("bl",   80);
    g_settings.led_r            = p.getUChar("lr",   0);
    g_settings.led_g            = p.getUChar("lg",   0);
    g_settings.led_b            = p.getUChar("lb",   200);
    g_settings.bg_r             = p.getUChar("bgr",  20);
    g_settings.bg_g             = p.getUChar("bgg",  20);
    g_settings.bg_b             = p.getUChar("bgb",  40);
    g_settings.shock_threshold  = p.getFloat("sthr", 1.8f);
    g_settings.utc_offset_h     = (int8_t)p.getChar("tz", 0);
    strncpy(g_settings.weather_city,    p.getString("city",   "").c_str(), sizeof(g_settings.weather_city)    - 1);
    strncpy(g_settings.weather_api_key, p.getString("apikey", "").c_str(), sizeof(g_settings.weather_api_key) - 1);
    g_settings.weather_city   [sizeof(g_settings.weather_city)    - 1] = '\0';
    g_settings.weather_api_key[sizeof(g_settings.weather_api_key) - 1] = '\0';
    p.end();
}

void settings_save() {
    Preferences p;
    p.begin(NS, false);
    p.putUChar ("bl",    g_settings.backlight);
    p.putUChar ("lr",    g_settings.led_r);
    p.putUChar ("lg",    g_settings.led_g);
    p.putUChar ("lb",    g_settings.led_b);
    p.putUChar ("bgr",   g_settings.bg_r);
    p.putUChar ("bgg",   g_settings.bg_g);
    p.putUChar ("bgb",   g_settings.bg_b);
    p.putFloat ("sthr",  g_settings.shock_threshold);
    p.putChar  ("tz",    g_settings.utc_offset_h);
    p.putString("city",  g_settings.weather_city);
    p.putString("apikey",g_settings.weather_api_key);
    p.end();
}

void settings_reset() {
    Preferences p;
    p.begin(NS, false);
    p.clear();
    p.end();
    settings_load();   // reload defaults
}
