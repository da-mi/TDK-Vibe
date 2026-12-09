#include "clock_screen.h"
#include "settings.h"
#include "LVGL_Driver.h"
#include "Display_ST7789.h"
#include <lvgl.h>
#include <math.h>
#include <time.h>

LV_FONT_DECLARE(big_font_72);

static bool     ntp_configured = false;
static uint32_t last_sec_ms    = 0;
static bool     clock_landscape = true;
static uint32_t last_orient_ms  = 0;

static lv_obj_t *scr_clock = nullptr;
// Landscape labels
static lv_obj_t *lbl_time_l = nullptr;
static lv_obj_t *lbl_date_l = nullptr;
// Portrait labels
static lv_obj_t *lbl_hour_p = nullptr;
static lv_obj_t *lbl_min_p  = nullptr;
static lv_obj_t *lbl_date_p = nullptr;

static void apply_clock_layout(bool landscape) {
    if (!lbl_time_l || !lbl_date_l || !lbl_hour_p || !lbl_min_p || !lbl_date_p) return;

    if (landscape) {
        lv_obj_add_flag(lbl_hour_p, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_min_p, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_date_p, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lbl_time_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lbl_date_l, LV_OBJ_FLAG_HIDDEN);

        lv_obj_set_width(lbl_time_l, LCD_HEIGHT);
        lv_obj_align(lbl_time_l, LV_ALIGN_CENTER, 0, 8);
        lv_obj_align(lbl_date_l, LV_ALIGN_TOP_MID, 0, 6);
    } else {
        lv_obj_add_flag(lbl_time_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_date_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lbl_hour_p, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lbl_min_p, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lbl_date_p, LV_OBJ_FLAG_HIDDEN);

        lv_obj_set_width(lbl_hour_p, LCD_WIDTH);
        lv_obj_set_width(lbl_min_p, LCD_WIDTH);
        lv_obj_set_width(lbl_date_p, LCD_WIDTH);
        lv_obj_align(lbl_date_p, LV_ALIGN_TOP_MID, 0, 10);
        lv_obj_align(lbl_hour_p, LV_ALIGN_TOP_MID, 0, 52);
        lv_obj_align(lbl_min_p, LV_ALIGN_TOP_MID, 0, 152);
    }
}

// ── Screen creation ───────────────────────────────────────────────────────────
// Full landscape 320×172. Layout:
//   centre : "HH:MM" big_font_72
//   top    : "Weekday DD Month YYYY" font_16
static void create_screen() {
    scr_clock = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_clock, lv_color_make(8, 8, 24), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_clock, LV_OPA_COVER, LV_PART_MAIN);

    lbl_time_l = lv_label_create(scr_clock);
    lv_label_set_text(lbl_time_l, "--:--");
    lv_obj_set_style_text_font(lbl_time_l, &big_font_72, LV_PART_MAIN);
    lv_label_set_long_mode(lbl_time_l, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_letter_space(lbl_time_l, 0, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl_time_l, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_time_l, lv_color_white(), LV_PART_MAIN);

    // Landscape date — top subtitle
    lbl_date_l = lv_label_create(scr_clock);
    lv_label_set_text(lbl_date_l, "---");
    lv_obj_set_style_text_font(lbl_date_l, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_date_l, lv_color_make(150, 150, 150), LV_PART_MAIN);

    // Portrait layout: separate hour and minute lines
    lbl_hour_p = lv_label_create(scr_clock);
    lv_label_set_text(lbl_hour_p, "--");
    lv_obj_set_style_text_font(lbl_hour_p, &big_font_72, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl_hour_p, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_hour_p, lv_color_white(), LV_PART_MAIN);
    lv_obj_add_flag(lbl_hour_p, LV_OBJ_FLAG_HIDDEN);

    lbl_min_p = lv_label_create(scr_clock);
    lv_label_set_text(lbl_min_p, "--");
    lv_obj_set_style_text_font(lbl_min_p, &big_font_72, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl_min_p, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_min_p, lv_color_white(), LV_PART_MAIN);
    lv_obj_add_flag(lbl_min_p, LV_OBJ_FLAG_HIDDEN);

    lbl_date_p = lv_label_create(scr_clock);
    lv_label_set_text(lbl_date_p, "---");
    lv_obj_set_style_text_font(lbl_date_p, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl_date_p, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_date_p, lv_color_make(150, 150, 150), LV_PART_MAIN);
    lv_obj_add_flag(lbl_date_p, LV_OBJ_FLAG_HIDDEN);

    apply_clock_layout(clock_landscape);
}

// ── Public API ────────────────────────────────────────────────────────────────

void clock_init_ntp(int8_t utc_offset_h) {
    if (!ntp_configured) {
        configTime((long)utc_offset_h * 3600L, 0, "pool.ntp.org", "time.nist.gov");
        ntp_configured = true;
        Serial.printf("[Clock] NTP configured, UTC%+d\n", utc_offset_h);
    }
}

void clock_show() {
    if (!scr_clock) create_screen();
    clock_landscape = true;
    Lvgl_SetOrientation(clock_landscape);
    apply_clock_layout(clock_landscape);
    lv_scr_load(scr_clock);
}

void clock_loop(float ax, float ay, float az) {
    if (!scr_clock) return;
    uint32_t now = millis();

    // Portrait only when X carries gravity. Y/Z dominant stay landscape.
    float aax = fabsf(ax), aay = fabsf(ay), aaz = fabsf(az);
    bool x_dominant = (aax > 0.65f) && (aax > aay * 1.10f) && (aax > aaz * 1.10f);
    bool want_landscape = !x_dominant;

    if (want_landscape != clock_landscape && (now - last_orient_ms) > 350) {
        clock_landscape = want_landscape;
        last_orient_ms = now;
        Lvgl_SetOrientation(clock_landscape);
        apply_clock_layout(clock_landscape);
        lv_obj_invalidate(scr_clock);
    }

    if (now - last_sec_ms >= 1000) {
        last_sec_ms = now;

        struct tm ti = {};
        if (getLocalTime(&ti, 0)) {
            char hhmm[8], hbuf[4], mbuf[4], d_land[28], d_port[20];
            strftime(hhmm,   sizeof(hhmm),   "%H:%M",        &ti);
            strftime(hbuf,   sizeof(hbuf),   "%H",           &ti);
            strftime(mbuf,   sizeof(mbuf),   "%M",           &ti);
            strftime(d_land, sizeof(d_land), "%A  %d %B %Y", &ti);
            strftime(d_port, sizeof(d_port), "%a %d %b %Y",  &ti);

            lv_label_set_text(lbl_time_l, hhmm);
            lv_label_set_text(lbl_date_l, d_land);
            lv_label_set_text(lbl_hour_p, hbuf);
            lv_label_set_text(lbl_min_p, mbuf);
            lv_label_set_text(lbl_date_p, d_port);
        } else {
            lv_label_set_text(lbl_time_l, "--:--");
            lv_label_set_text(lbl_date_l, "Syncing NTP...");
            lv_label_set_text(lbl_hour_p, "--");
            lv_label_set_text(lbl_min_p, "--");
            lv_label_set_text(lbl_date_p, "Syncing NTP");
        }
    }

}

void clock_refresh_settings() {
    ntp_configured = false;
    clock_init_ntp(g_settings.utc_offset_h);
}
