#include "LVGL_Driver.h"

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf1[LVGL_BUF_LEN];
static lv_color_t buf2[LVGL_BUF_LEN];
static lv_disp_drv_t disp_drv;   // file-scope so Lvgl_SetOrientation can update it
static lv_disp_t    *_disp = nullptr;

void Lvgl_Display_LCD(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p)
{
  LCD_addWindow(area->x1, area->y1, area->x2, area->y2, (uint16_t *)&color_p->full);
  lv_disp_flush_ready(disp_drv);
}

void Lvgl_Touchpad_Read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data)
{
  // No touchscreen on this board
}

void example_increase_lvgl_tick(void *arg)
{
  lv_tick_inc(EXAMPLE_LVGL_TICK_PERIOD_MS);
}

void Lvgl_Init(void)
{
  lv_init();
  lv_disp_draw_buf_init(&draw_buf, buf1, buf2, LVGL_BUF_LEN);

  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res      = LVGL_WIDTH;
  disp_drv.ver_res      = LVGL_HEIGHT;
  disp_drv.flush_cb     = Lvgl_Display_LCD;
  disp_drv.draw_buf     = &draw_buf;
  _disp = lv_disp_drv_register(&disp_drv);

  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type    = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = Lvgl_Touchpad_Read;
  lv_indev_drv_register(&indev_drv);

  const esp_timer_create_args_t lvgl_tick_timer_args = {
    .callback = &example_increase_lvgl_tick,
    .name     = "lvgl_tick"
  };
  esp_timer_handle_t lvgl_tick_timer = NULL;
  esp_timer_create(&lvgl_tick_timer_args, &lvgl_tick_timer);
  esp_timer_start_periodic(lvgl_tick_timer, EXAMPLE_LVGL_TICK_PERIOD_MS * 1000);
}

void Lvgl_SetOrientation(bool landscape)
{
  LCD_SetOrientation(landscape);
  disp_drv.hor_res = landscape ? LCD_HEIGHT : LCD_WIDTH;
  disp_drv.ver_res = landscape ? LCD_WIDTH  : LCD_HEIGHT;
  lv_disp_drv_update(_disp, &disp_drv);
}

void Timer_Loop(void)
{
  lv_timer_handler();
}
