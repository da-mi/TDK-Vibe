#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

// HTTPClient in weather_fetch() plus WiFi call chains exceed the 8 KB default.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);
#include "Display_ST7789.h"
#include "LVGL_Driver.h"
#include "settings.h"
#include "wifi_manager.h"
#include "imu.h"
#include "ui.h"
#include "plot_screen.h"
#include "clock_screen.h"

// ── RGB LED ───────────────────────────────────────────────────────────────────
#define LED_PIN   8
#define LED_COUNT 1
Adafruit_NeoPixel led(LED_COUNT, LED_PIN, NEO_RGB + NEO_KHZ800);

// ── BOOT button ───────────────────────────────────────────────────────────────
#define BOOT_BTN 9

// ── Display mode ──────────────────────────────────────────────────────────────
enum DisplayMode {
    MODE_STATUS     = 0,
    MODE_ACCEL_PLOT = 1,
    MODE_GYRO_PLOT  = 2,
    MODE_ACCEL_BAR  = 3,
    MODE_CLOCK      = 4,
    MODE_COUNT      = 5
};
static DisplayMode cur_mode = MODE_STATUS;

static void switch_mode(DisplayMode m) {
    cur_mode = m;
    switch (m) {
    case MODE_STATUS:     ui_show_status_screen(); break;
    case MODE_ACCEL_PLOT: plot_show_accel();        break;
    case MODE_GYRO_PLOT:  plot_show_gyro();         break;
    case MODE_ACCEL_BAR:  plot_show_bars();         break;
    case MODE_CLOCK:      clock_show();             break;
    default: break;
    }
    Serial.printf("[Mode] %d\n", (int)m);
}

// ── Timers & state ────────────────────────────────────────────────────────────
static uint32_t last_imu_tick     = 0;
static uint32_t last_display_tick = 0;
static uint32_t last_status_tick  = 0;
static uint32_t last_btn_tick     = 0;
static uint32_t last_lvgl_tick    = 0;   // for Timer_Loop throttle
static bool     btn_last          = HIGH;
static uint32_t btn_pressed_at    = 0;   // millis() when BOOT went LOW
static bool     btn_reset_fired   = false; // guard: reset triggered once per hold

static uint32_t shock_until = 0;
static int      shock_phase = -1;

static ImuData  last_imu   = {};

// Actual IMU sample rate measurement
static uint32_t imu_read_count = 0;
static uint32_t imu_rate_tick  = 0;
static float    imu_actual_hz  = 500.0f;

// ── Callbacks ─────────────────────────────────────────────────────────────────
void onColorChange(uint8_t r, uint8_t g, uint8_t b) {
    if (millis() >= shock_until) {
        led.setPixelColor(0, r, g, b);
        led.show();
    }
    ui_update_color(r, g, b);
    char hex[8];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", r, g, b);
    Serial.printf("[LED] %s\n", hex);
}

// ── UI sync ───────────────────────────────────────────────────────────────────
static void syncStatusUI() {
    const char *mode = (wifi_manager_state() == WS_AP_MODE) ? "AP" : "STA";
    ui_update_status(mode,
                     wifi_manager_ssid().c_str(),
                     wifi_manager_ip().c_str());
}

static void apply_settings() {
    Set_Backlight(g_settings.backlight);
    led.setPixelColor(0, g_settings.led_r, g_settings.led_g, g_settings.led_b);
    led.show();
    ui_update_color(g_settings.led_r, g_settings.led_g, g_settings.led_b);
    ui_set_bg_color(g_settings.bg_r,  g_settings.bg_g,  g_settings.bg_b);
    imu_set_shock_threshold(g_settings.shock_threshold);
}

// ─────────────────────────────────────────────────────────────────────────────

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\n[Boot] TDK Vibe starting...");

    settings_load();

    LCD_Init();
    Set_Backlight(g_settings.backlight);
    Lvgl_Init();
    ui_init();
    Timer_Loop();

    led.begin();
    led.setBrightness(80);
    apply_settings();

    ui_update_status("--", "--", "--");
    Timer_Loop();

    pinMode(BOOT_BTN, INPUT_PULLUP);

    imu_init();

    wifi_manager_init(onColorChange);
    syncStatusUI();
    onColorChange(wifi_manager_r(), wifi_manager_g(), wifi_manager_b());

    last_imu_tick     = millis();
    last_display_tick = millis();
    last_status_tick  = millis();
    last_lvgl_tick    = millis();
    imu_rate_tick     = millis();

    Serial.println("[Boot] Ready. BOOT: short press = cycle mode | hold 5 s = factory reset.");
    wifi_manager_print_status();
}

void loop() {
    wifi_manager_loop();

    uint32_t now = millis();

    // ── Apply web-triggered settings changes ─────────────────────────────────
    if (g_settings_dirty) {
        g_settings_dirty = false;
        apply_settings();
        clock_refresh_settings();
        syncStatusUI();
    }

    // ── LVGL timer — throttled on high-speed modes to free CPU for IMU ───────
    // On STATUS/CLOCK/ACCEL_BAR: update every 16 ms (≈60 Hz — smooth enough).
    // On ACCEL_PLOT/GYRO_PLOT: update at 33 ms (30 Hz) so the loop
    // executes mostly in 1 ms IMU-read iterations between LVGL frames.
    {
        uint32_t lvgl_interval = 16;
        if (cur_mode == MODE_ACCEL_PLOT ||
            cur_mode == MODE_GYRO_PLOT) {
            lvgl_interval = 33;
        }
        if (now - last_lvgl_tick >= lvgl_interval) {
            last_lvgl_tick = now;
            Timer_Loop();
        }
    }

    // ── BOOT button — short press: cycle mode | long press (5 s): factory reset ──
    bool btn_now = digitalRead(BOOT_BTN);
    if (btn_now == LOW && btn_last == HIGH) {
        // Button just pressed
        btn_pressed_at  = now;
        btn_reset_fired = false;
    }
    if (btn_now == LOW && !btn_reset_fired) {
        uint32_t held = now - btn_pressed_at;
        if (held >= 5000) {
            // 5-second hold: flash LED red to confirm, then factory reset
            btn_reset_fired = true;
            Serial.println("[Boot] BOOT held 5 s — factory reset!");
            for (int i = 0; i < 6; i++) {
                led.setPixelColor(0, (i % 2 == 0) ? 255 : 0, 0, 0);
                led.show();
                delay(150);
            }
            wifi_manager_factory_reset(); // clears NVS and reboots
        }
    }
    if (btn_now == HIGH && btn_last == LOW) {
        // Button released: treat as short press only if not a long-press reset
        if (!btn_reset_fired && (now - btn_pressed_at) > 50 && (now - last_btn_tick) > 200) {
            last_btn_tick = now;
            switch_mode((DisplayMode)((cur_mode + 1) % MODE_COUNT));
        }
    }
    btn_last = btn_now;

    // ── IMU read at 1 ms (up to ≈1000 Hz) ───────────────────────────────────
    if (now - last_imu_tick >= 1) {
        last_imu_tick = now;

        // Track actual sample rate
        imu_read_count++;
        if (now - imu_rate_tick >= 1000) {
            imu_actual_hz  = (float)imu_read_count;
            imu_read_count = 0;
            imu_rate_tick  = now;
        }

        ImuData d = imu_read();
        if (d.valid) {
            last_imu = d;

            if (imu_had_shock())
                shock_until = now + 500;

            wifi_manager_set_imu(d.ax, d.ay, d.az, d.gx, d.gy, d.gz,
                                  now < shock_until);

            // Push to line charts at full sensor rate
            if (cur_mode == MODE_ACCEL_PLOT)
                plot_push_accel(d.ax, d.ay, d.az);
            else if (cur_mode == MODE_GYRO_PLOT)
                plot_push_gyro(d.gx, d.gy, d.gz);
        }

        // ── Shock LED blink (phase-based, changes every 100 ms) ──────────────
        {
            bool shock_active = (now < shock_until);
            int  phase = shock_active ? ((int)(now / 100) % 2) : -1;
            if (phase != shock_phase) {
                shock_phase = phase;
                if (phase == 0)
                    led.setPixelColor(0, 255, 0, 0);   // red
                else if (phase == 1)
                    led.setPixelColor(0, 0, 0, 0);     // off
                else
                    led.setPixelColor(0, g_settings.led_r,
                                         g_settings.led_g,
                                         g_settings.led_b);
                led.show();
            }
        }
    }

    // ── Display update at 50 ms (20 Hz) ──────────────────────────────────────
    if (now - last_display_tick >= 50) {
        last_display_tick = now;

        switch (cur_mode) {
        case MODE_STATUS:
            ui_update_imu(last_imu.ax, last_imu.ay, last_imu.az,
                          last_imu.gx, last_imu.gy, last_imu.gz);
            break;
        case MODE_ACCEL_PLOT:
        case MODE_GYRO_PLOT:
            // Data pushed in IMU section above at full rate
            break;
        case MODE_ACCEL_BAR:
            plot_update_bars(last_imu.ax, last_imu.ay, last_imu.az);
            break;
        case MODE_CLOCK:
            clock_loop(last_imu.ax, last_imu.ay, last_imu.az);
            break;
        default: break;
        }
        // Push orientation to web page
        { float r,p,y; imu_get_rpy(&r,&p,&y); wifi_manager_set_rpy(r,p,y);
          float qw,qx,qy,qz; imu_get_quat(&qw,&qx,&qy,&qz); wifi_manager_set_quat(qw,qx,qy,qz); }
    }

    // ── Periodic serial status every 5 s ─────────────────────────────────────
    if (now - last_status_tick >= 5000) {
        last_status_tick = now;
        wifi_manager_print_status();
        Serial.printf("[IMU] rate=%.0f Hz\n", imu_actual_hz);
        if (cur_mode == MODE_STATUS) syncStatusUI();
    }

    delay(0);
}
