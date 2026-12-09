#include "plot_screen.h"
#include "LVGL_Driver.h"
#include "Display_ST7789.h"
#include <lvgl.h>
#include <math.h>

// ── Constants ─────────────────────────────────────────────────────────────────
#define PLOT_SAMPLES  120
#define ACCEL_SCALE   100    // internal units: 1 g = 100
#define GYRO_SCALE    10     // internal units: 1 dps = 10

// Chart value ranges
// Accel [-200,200] + hdiv=3 → grid lines at −100, 0, +100  (±1 g)
// Gyro  [-1000,1000] + hdiv=3 → grid lines at −500, 0, +500 (±50 dps)
#define ACCEL_Y_MIN  -200
#define ACCEL_Y_MAX   200
#define GYRO_Y_MIN  -1000
#define GYRO_Y_MAX   1000

// Landscape dimensions
#define PW  LCD_HEIGHT   // 320
#define PH  LCD_WIDTH    // 172
#define TITLE_H  20

// ── Screen handles ─────────────────────────────────────────────────────────────
static lv_obj_t *scr_accel = nullptr;
static lv_obj_t *scr_gyro  = nullptr;
static lv_obj_t *scr_bars  = nullptr;

static lv_obj_t          *chart_accel  = nullptr;
static lv_chart_series_t *accel_ser[3] = {};

static lv_obj_t          *chart_gyro   = nullptr;
static lv_chart_series_t *gyro_ser[3]  = {};

static lv_obj_t *bar[3]     = {};
static lv_obj_t *val_lbl[3] = {};
static float     bar_ema[3] = {};

// ── Axis colour helpers ────────────────────────────────────────────────────────
static lv_color_t col_x() { return lv_color_make(255, 90, 90); }
static lv_color_t col_y() { return lv_color_make(90, 220, 90);  }
static lv_color_t col_z() { return lv_color_make(90, 160, 255); }

// ── Shared screen factory ──────────────────────────────────────────────────────
static lv_obj_t *make_screen(const char *title) {
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_make(10, 10, 25), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t *lbl = lv_label_create(scr);
    lv_label_set_text(lbl, title);
    lv_obj_set_style_text_color(lbl, lv_color_make(180, 180, 180), LV_PART_MAIN);
    lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, 3);

    // Axis legend: X  Y  Z — top-right
    const char   *ax_names[] = {"X", "Y", "Z"};
    lv_color_t    ax_cols[]  = {col_x(), col_y(), col_z()};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *a = lv_label_create(scr);
        lv_label_set_text(a, ax_names[i]);
        lv_obj_set_style_text_color(a, ax_cols[i], LV_PART_MAIN);
        lv_obj_align(a, LV_ALIGN_TOP_RIGHT, -32 + i * 14, 3);
    }
    return scr;
}

// Add Y-axis value labels at the three hdiv=3 grid-line positions.
// hi/mid/lo: text for top, centre, bottom grid line.
static void add_grid_labels(lv_obj_t *scr,
                             const char *hi, const char *mid, const char *lo) {
    // Grid lines are at 25 %, 50 %, 75 % of chart drawable height.
    // Chart: y starts at TITLE_H=20, height = PH-TITLE_H=152, 2px padding each side.
    // drawable_h = 148.  Grid positions from screen top:
    //   25 %: TITLE_H + 2 + 148*0.25 ≈ 59    (top grid  = +1g / +50dps)
    //   50 %: TITLE_H + 2 + 148*0.50 ≈ 96    (centre    = 0)
    //   75 %: TITLE_H + 2 + 148*0.75 ≈ 133   (bottom grid = -1g / -50dps)
    const int ys[3]          = { 59, 96, 133 };
    const char *txts[3]      = { hi, mid, lo };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *l = lv_label_create(scr);
        lv_label_set_text(l, txts[i]);
        lv_obj_set_style_text_color(l, lv_color_make(70, 130, 70), LV_PART_MAIN);
        lv_obj_set_pos(l, 2, ys[i] - 7);   // –7 to centre label on the line
    }
}

static void add_horizontal_grid_lines(lv_obj_t *scr) {
    static const lv_point_t line_top[2] = {{0, 59}, {PW - 1, 59}};
    static const lv_point_t line_mid[2] = {{0, 96}, {PW - 1, 96}};
    static const lv_point_t line_bot[2] = {{0, 133}, {PW - 1, 133}};
    const lv_point_t *lines[3] = {line_top, line_mid, line_bot};

    for (int i = 0; i < 3; i++) {
        lv_obj_t *ln = lv_line_create(scr);
        lv_line_set_points(ln, lines[i], 2);
        lv_obj_set_style_line_color(ln, lv_color_make(52, 92, 52), LV_PART_MAIN);
        lv_obj_set_style_line_opa(ln, LV_OPA_60, LV_PART_MAIN);
        lv_obj_set_style_line_width(ln, 1, LV_PART_MAIN);
    }
}

// ── Line chart factory ─────────────────────────────────────────────────────────
static lv_obj_t *make_line_chart(lv_obj_t *parent,
                                  lv_coord_t y_min, lv_coord_t y_max,
                                  lv_chart_series_t **ser_out) {
    lv_obj_t *chart = lv_chart_create(parent);
    lv_obj_set_size(chart, PW, PH - TITLE_H);
    lv_obj_align(chart, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_set_style_bg_color(chart, lv_color_make(10, 10, 25), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(chart, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_width(chart, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(chart, 2, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_make(52, 92, 52), LV_PART_MAIN);
    lv_obj_set_style_line_opa(chart, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR);   // hide dots

    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_point_count(chart, PLOT_SAMPLES);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, y_min, y_max);
    // hdiv=3 → 4 segments → grid at ±25 % of range = ±1 g / ±50 dps
    lv_chart_set_div_line_count(chart, 3, 0);

    lv_color_t cols[3] = {col_x(), col_y(), col_z()};
    for (int i = 0; i < 3; i++) {
        ser_out[i] = lv_chart_add_series(chart, cols[i], LV_CHART_AXIS_PRIMARY_Y);
        for (int j = 0; j < PLOT_SAMPLES; j++)
            lv_chart_set_next_value(chart, ser_out[i], 0);
    }
    return chart;
}

// ── Screen init functions ─────────────────────────────────────────────────────
static void init_accel_screen() {
    scr_accel   = make_screen("ACCELEROMETER (g)");
    chart_accel = make_line_chart(scr_accel, ACCEL_Y_MIN, ACCEL_Y_MAX, accel_ser);
    add_horizontal_grid_lines(scr_accel);
    add_grid_labels(scr_accel, "+1g", "0g", "-1g");
}

static void init_gyro_screen() {
    scr_gyro   = make_screen("GYROSCOPE (dps)");
    chart_gyro = make_line_chart(scr_gyro, GYRO_Y_MIN, GYRO_Y_MAX, gyro_ser);
    add_horizontal_grid_lines(scr_gyro);
    add_grid_labels(scr_gyro, "+50", "0", "-50");
}

static void init_bars_screen() {
    scr_bars = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_bars, lv_color_make(10, 10, 25), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_bars, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t *title = lv_label_create(scr_bars);
    lv_label_set_text(title, "ACCELEROMETER LEVEL");
    lv_obj_set_style_text_color(title, lv_color_make(180, 180, 180), LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 3);

    const int   bar_w  = 50;
    const int   bar_h  = 110;
    const int   gap    = 43;
    const int   bar_y  = TITLE_H + (PH - TITLE_H - bar_h) / 2;

    const lv_color_t  bar_cols[3] = {col_x(), col_y(), col_z()};
    const char       *names[3]    = {"X", "Y", "Z"};

    for (int i = 0; i < 3; i++) {
        int bx = gap + i * (bar_w + gap);

        lv_obj_t *axlbl = lv_label_create(scr_bars);
        lv_label_set_text(axlbl, names[i]);
        lv_obj_set_style_text_color(axlbl, bar_cols[i], LV_PART_MAIN);
        lv_obj_set_pos(axlbl, bx + bar_w / 2 - 4, TITLE_H + 2);

        // Symmetrical vertical bar — ±1 g (scaled ×100 → ±100)
        bar[i] = lv_bar_create(scr_bars);
        lv_obj_set_size(bar[i], bar_w, bar_h);
        lv_obj_set_pos(bar[i], bx, bar_y);
        lv_bar_set_mode(bar[i], LV_BAR_MODE_SYMMETRICAL);
        lv_bar_set_range(bar[i], -100, 100);
        lv_bar_set_value(bar[i], 0, LV_ANIM_OFF);

        lv_obj_set_style_bg_color(bar[i], lv_color_make(30, 30, 50), LV_PART_MAIN);
        lv_obj_set_style_radius(bar[i], 4, LV_PART_MAIN);
        lv_obj_set_style_border_width(bar[i], 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(bar[i], bar_cols[i], LV_PART_INDICATOR);
        lv_obj_set_style_radius(bar[i], 4, LV_PART_INDICATOR);

        val_lbl[i] = lv_label_create(scr_bars);
        lv_label_set_text(val_lbl[i], "0.00");
        lv_obj_set_style_text_color(val_lbl[i], bar_cols[i], LV_PART_MAIN);
        lv_obj_set_pos(val_lbl[i], bx, bar_y + bar_h + 4);
    }
}

// ── Public API ────────────────────────────────────────────────────────────────

void plot_show_accel() {
    if (!scr_accel) init_accel_screen();
    Lvgl_SetOrientation(true);
    lv_scr_load(scr_accel);
}

void plot_show_gyro() {
    if (!scr_gyro) init_gyro_screen();
    Lvgl_SetOrientation(true);
    lv_scr_load(scr_gyro);
}

void plot_show_bars() {
    if (!scr_bars) init_bars_screen();
    Lvgl_SetOrientation(true);
    lv_scr_load(scr_bars);
}

void plot_push_accel(float ax, float ay, float az) {
    if (!chart_accel) return;
    auto clamp = [](float v, int lo, int hi) -> lv_coord_t {
        int iv = (int)(v * ACCEL_SCALE);
        return (lv_coord_t)(iv < lo ? lo : iv > hi ? hi : iv);
    };
    lv_chart_set_next_value(chart_accel, accel_ser[0], clamp(ax, ACCEL_Y_MIN, ACCEL_Y_MAX));
    lv_chart_set_next_value(chart_accel, accel_ser[1], clamp(ay, ACCEL_Y_MIN, ACCEL_Y_MAX));
    lv_chart_set_next_value(chart_accel, accel_ser[2], clamp(az, ACCEL_Y_MIN, ACCEL_Y_MAX));
}

void plot_push_gyro(float gx, float gy, float gz) {
    if (!chart_gyro) return;
    auto clamp = [](float v, int lo, int hi) -> lv_coord_t {
        int iv = (int)(v * GYRO_SCALE);
        return (lv_coord_t)(iv < lo ? lo : iv > hi ? hi : iv);
    };
    lv_chart_set_next_value(chart_gyro, gyro_ser[0], clamp(gx, GYRO_Y_MIN, GYRO_Y_MAX));
    lv_chart_set_next_value(chart_gyro, gyro_ser[1], clamp(gy, GYRO_Y_MIN, GYRO_Y_MAX));
    lv_chart_set_next_value(chart_gyro, gyro_ser[2], clamp(gz, GYRO_Y_MIN, GYRO_Y_MAX));
}

void plot_update_bars(float ax, float ay, float az) {
    if (!scr_bars) return;
    const float alpha = 0.50f;   // EMA — 50% blend gives ~50ms response at 20Hz update rate
    float vals[3] = {ax, ay, az};
    for (int i = 0; i < 3; i++) {
        bar_ema[i] = bar_ema[i] * (1.0f - alpha) + vals[i] * alpha;
        int iv = (int)(bar_ema[i] * 100.0f);
        if (iv >  100) iv =  100;
        if (iv < -100) iv = -100;
        lv_bar_set_value(bar[i], iv, LV_ANIM_OFF);
        char buf[10];
        snprintf(buf, sizeof(buf), "%+.2f", bar_ema[i]);
        lv_label_set_text(val_lbl[i], buf);
    }
}
