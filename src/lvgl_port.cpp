#include "lvgl_port.h"
#include "gt911.h"
#include "board_config.h"
#include "esp_heap_caps.h"

// Puffergröße: 2 Partial-Puffer mit je 40 Zeilen (800 x 40 Pixel, RGB565)
#define LVGL_BUF_LINES   40
#define LVGL_BUF_PIXELS  (LCD_HOR_RES * LVGL_BUF_LINES)

static esp_lcd_panel_handle_t s_panel = nullptr;
static GT911 *s_touch = nullptr;
static lv_display_t *s_disp = nullptr;
static lv_indev_t *s_indev = nullptr;
static lv_color_t *s_buf1 = nullptr;
static lv_color_t *s_buf2 = nullptr;

TouchPoint g_touch_point;
uint32_t g_last_touch_ms = 0;

// Flush-Callback: Bereich an das LCD-Panel schicken
static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    int32_t w = area->x2 - area->x1 + 1;
    int32_t h = area->y2 - area->y1 + 1;
    esp_lcd_panel_draw_bitmap(s_panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, px_map);
    lv_display_flush_ready(disp);
    (void)w;
    (void)h;
}

// Touch-Read-Callback: GT911 abfragen
static void lvgl_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    uint16_t x = 0, y = 0;
    if (s_touch && s_touch->read(x, y)) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = x;
        data->point.y = y;
        g_touch_point = { (int16_t)x, (int16_t)y, true };
        g_last_touch_ms = millis();
#ifdef TOUCH_DEBUG
        Serial.printf("[LVGL] PRESSED x=%d y=%d\n", (int)data->point.x, (int)data->point.y);
#endif
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
        g_touch_point.pressed = false;
    }
}

bool lvgl_port_init(esp_lcd_panel_handle_t panel, GT911 *tp)
{
    s_panel = panel;
    s_touch = tp;

    lv_init();

    // Zeichenpuffer im PSRAM (8 MB) allozieren
    s_buf1 = (lv_color_t *)heap_caps_malloc(LVGL_BUF_PIXELS * sizeof(lv_color_t),
                                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_buf2 = (lv_color_t *)heap_caps_malloc(LVGL_BUF_PIXELS * sizeof(lv_color_t),
                                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_buf1 || !s_buf2) {
        Serial.println("LVGL: Puffer-Allokation fehlgeschlagen! (PSRAM?)");
        return false;
    }

    s_disp = lv_display_create(LCD_HOR_RES, LCD_VER_RES);
    lv_display_set_buffers(s_disp, s_buf1, s_buf2,
                           LVGL_BUF_PIXELS * sizeof(lv_color_t),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_disp, lvgl_flush_cb);

    s_indev = lv_indev_create();
    lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(s_indev, s_disp);
    lv_indev_set_read_cb(s_indev, lvgl_touch_read_cb);

    Serial.printf("LVGL %d.%d.%d initialisiert (%dx%d)\n",
                  LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
                  LCD_HOR_RES, LCD_VER_RES);
    return true;
}

void lvgl_port_task()
{
    static uint32_t last_tick = 0;
    uint32_t now = millis();
    lv_tick_inc(now - last_tick);
    last_tick = now;
    lv_timer_handler();
}
