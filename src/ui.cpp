#include "ui.h"
#include "settings.h"
#include "Display_ST7789.h"
#include "LVGL_Driver.h"

static lv_obj_t *scr_status = nullptr;

// WiFi info labels
static lv_obj_t *lbl_title;
static lv_obj_t *lbl_author;
static lv_obj_t *lbl_mode;
static lv_obj_t *lbl_ssid;
static lv_obj_t *lbl_ip;
static lv_obj_t *lbl_color;

// IMU section headers
static lv_obj_t *lbl_accel_hdr;
static lv_obj_t *lbl_gyro_hdr;

// IMU value labels
static lv_obj_t *lbl_ax, *lbl_ay, *lbl_az;
static lv_obj_t *lbl_gx, *lbl_gy, *lbl_gz;

// Current background color (tracked for text-color luminance logic)
static uint8_t _bg_r, _bg_g, _bg_b;

// ── Helpers ───────────────────────────────────────────────────────────────────
static uint8_t luminance(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)r * 77 / 255 + (uint16_t)g * 150 / 255 + (uint16_t)b * 29 / 255;
}

static void setAllTextColor(lv_color_t c) {
    lv_obj_set_style_text_color(lbl_title,     c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_author,    c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_mode,      c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_ssid,      c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_ip,        c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_color,     c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_accel_hdr, c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_gyro_hdr,  c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_ax,        c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_ay,        c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_az,        c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_gx,        c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_gy,        c, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_gz,        c, LV_PART_MAIN);
}

// ── Public API ────────────────────────────────────────────────────────────────
void ui_init() {
    // Use background color from loaded settings
    _bg_r = g_settings.bg_r;
    _bg_g = g_settings.bg_g;
    _bg_b = g_settings.bg_b;

    scr_status = lv_scr_act();
    lv_obj_set_style_bg_color(scr_status,
        lv_color_make(_bg_r, _bg_g, _bg_b), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_status, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(scr_status, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_width(scr_status, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(scr_status, 0, LV_PART_MAIN);

    lbl_title = lv_label_create(scr_status);
    lv_label_set_text(lbl_title, "TDK Vibe");
    lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, 6);

    lbl_author = lv_label_create(scr_status);
    lv_label_set_text(lbl_author, "by dami");
    lv_obj_align(lbl_author, LV_ALIGN_BOTTOM_RIGHT, -6, -6);

    lbl_mode = lv_label_create(scr_status);
    lv_label_set_text(lbl_mode, "Mode: --");
    lv_obj_align(lbl_mode, LV_ALIGN_TOP_LEFT, 5, 30);

    lbl_ssid = lv_label_create(scr_status);
    lv_obj_set_width(lbl_ssid, LCD_WIDTH - 10);
    lv_label_set_long_mode(lbl_ssid, LV_LABEL_LONG_DOT);
    lv_label_set_text(lbl_ssid, "SSID: --");
    lv_obj_align(lbl_ssid, LV_ALIGN_TOP_LEFT, 5, 50);

    lbl_ip = lv_label_create(scr_status);
    lv_label_set_text(lbl_ip, "IP: --");
    lv_obj_align(lbl_ip, LV_ALIGN_TOP_LEFT, 5, 70);

    lbl_color = lv_label_create(scr_status);
    lv_label_set_text(lbl_color, "LED: --");
    lv_obj_align(lbl_color, LV_ALIGN_TOP_LEFT, 5, 90);

    // Accelerometer section
    lbl_accel_hdr = lv_label_create(scr_status);
    lv_label_set_text(lbl_accel_hdr, "-- ACCELEROMETER (g) --");
    lv_obj_align(lbl_accel_hdr, LV_ALIGN_TOP_MID, 0, 114);

    lbl_ax = lv_label_create(scr_status);
    lv_label_set_text(lbl_ax, "Ax: ---");
    lv_obj_align(lbl_ax, LV_ALIGN_TOP_LEFT, 5, 134);

    lbl_ay = lv_label_create(scr_status);
    lv_label_set_text(lbl_ay, "Ay: ---");
    lv_obj_align(lbl_ay, LV_ALIGN_TOP_LEFT, 5, 154);

    lbl_az = lv_label_create(scr_status);
    lv_label_set_text(lbl_az, "Az: ---");
    lv_obj_align(lbl_az, LV_ALIGN_TOP_LEFT, 5, 174);

    // Gyroscope section
    lbl_gyro_hdr = lv_label_create(scr_status);
    lv_label_set_text(lbl_gyro_hdr, "-- GYROSCOPE (dps) --");
    lv_obj_align(lbl_gyro_hdr, LV_ALIGN_TOP_MID, 0, 198);

    lbl_gx = lv_label_create(scr_status);
    lv_label_set_text(lbl_gx, "Gx: ---");
    lv_obj_align(lbl_gx, LV_ALIGN_TOP_LEFT, 5, 218);

    lbl_gy = lv_label_create(scr_status);
    lv_label_set_text(lbl_gy, "Gy: ---");
    lv_obj_align(lbl_gy, LV_ALIGN_TOP_LEFT, 5, 238);

    lbl_gz = lv_label_create(scr_status);
    lv_label_set_text(lbl_gz, "Gz: ---");
    lv_obj_align(lbl_gz, LV_ALIGN_TOP_LEFT, 5, 258);

    lv_color_t txt = luminance(_bg_r, _bg_g, _bg_b) > 128
                     ? lv_color_make(10, 10, 10)
                     : lv_color_white();
    setAllTextColor(txt);
}

void ui_show_status_screen() {
    Lvgl_SetOrientation(false);
    if (scr_status) lv_scr_load(scr_status);
}

void ui_update_status(const char *mode, const char *ssid, const char *ip) {
    char buf[80];
    snprintf(buf, sizeof(buf), "Mode: %s", mode);
    lv_label_set_text(lbl_mode, buf);
    snprintf(buf, sizeof(buf), "SSID: %s", ssid);
    lv_label_set_text(lbl_ssid, buf);
    snprintf(buf, sizeof(buf), "IP: %s", ip);
    lv_label_set_text(lbl_ip, buf);
}

void ui_update_color(uint8_t r, uint8_t g, uint8_t b) {
    // Update LED color label only — background is controlled by ui_set_bg_color
    char hex[24];
    snprintf(hex, sizeof(hex), "LED: #%02X%02X%02X", r, g, b);
    lv_label_set_text(lbl_color, hex);
}

void ui_set_bg_color(uint8_t r, uint8_t g, uint8_t b) {
    _bg_r = r; _bg_g = g; _bg_b = b;
    lv_obj_set_style_bg_color(scr_status, lv_color_make(r, g, b), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_status, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(scr_status, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_width(scr_status, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(scr_status, 0, LV_PART_MAIN);
    lv_color_t txt = luminance(r, g, b) > 128
                     ? lv_color_make(10, 10, 10)
                     : lv_color_white();
    setAllTextColor(txt);
}

void ui_update_imu(float ax, float ay, float az, float gx, float gy, float gz) {
    char buf[20];
    snprintf(buf, sizeof(buf), "Ax: %+.3f", ax); lv_label_set_text(lbl_ax, buf);
    snprintf(buf, sizeof(buf), "Ay: %+.3f", ay); lv_label_set_text(lbl_ay, buf);
    snprintf(buf, sizeof(buf), "Az: %+.3f", az); lv_label_set_text(lbl_az, buf);
    snprintf(buf, sizeof(buf), "Gx: %+.1f",  gx); lv_label_set_text(lbl_gx, buf);
    snprintf(buf, sizeof(buf), "Gy: %+.1f",  gy); lv_label_set_text(lbl_gy, buf);
    snprintf(buf, sizeof(buf), "Gz: %+.1f",  gz); lv_label_set_text(lbl_gz, buf);
}
