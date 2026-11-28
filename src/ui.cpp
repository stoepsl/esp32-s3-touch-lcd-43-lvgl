#include "ui.h"
#include "display.h"
#include "gt911.h"
#include "lvgl_port.h"
#include "board_config.h"
#include "lvgl.h"

static Display *s_display = nullptr;

// ---------- Button mit Klick-Zähler ----------
static void btn_event_cb(lv_event_t *e)
{
    lv_obj_t *label = (lv_obj_t *)lv_event_get_user_data(e);
    static int clicks = 0;
    clicks++;
    lv_label_set_text_fmt(label, "Klicks: %d", clicks);
}

// ---------- Temperatur-Slider (Werte vom Nano 33 BLE per I2C) ----------
// Bereich -20,0..+20,0 °C in 0,1-°C-Schritten (int32 in Zehnteln)
#define TEMP_SLIDER_MIN (-200)
#define TEMP_SLIDER_MAX (400)

static lv_obj_t *s_temp_slider = nullptr;
static lv_obj_t *s_temp_arc = nullptr;
static lv_obj_t *s_temp_label = nullptr;

static void set_temp_widgets(int32_t tenths)
{
    if (tenths < TEMP_SLIDER_MIN) tenths = TEMP_SLIDER_MIN;
    if (tenths > TEMP_SLIDER_MAX) tenths = TEMP_SLIDER_MAX;
    if (s_temp_slider) {
        lv_slider_set_value(s_temp_slider, tenths, LV_ANIM_OFF);
    }
    if (s_temp_arc) {
        lv_arc_set_value(s_temp_arc, tenths);
    }
    if (s_temp_label) {
        lv_label_set_text_fmt(s_temp_label, "%d.%d °C", tenths / 10, abs(tenths % 10));
    }
}

static void temp_slider_event_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target_obj(e);
    set_temp_widgets(lv_slider_get_value(slider));
}

void ui_set_temperature(float temp_c)
{
    set_temp_widgets((int32_t)lroundf(temp_c * 10.0f));
}

// ---------- Switch -> Backlight ----------
static void backlight_switch_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target_obj(e);
    bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    s_display->backlight(on);
}

// ---------- Live-Touch-Anzeige ----------
static lv_obj_t *s_touch_label = nullptr;

static void touch_label_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_touch_label) {
        return;
    }
    if (g_touch_point.pressed) {
        lv_label_set_text_fmt(s_touch_label, "Touch: x = %d, y = %d", g_touch_point.x, g_touch_point.y);
    } else {
        lv_label_set_text(s_touch_label, "Touch: keine Berührung");
    }
}

void build_demo_ui(Display *disp, GT911 *tp)
{
    (void)tp;
    s_display = disp;

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x14181D), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    // Titel
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "ESP32-S3-Touch-LCD-4.3");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xE8EAED), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 16);

    lv_obj_t *subtitle = lv_label_create(scr);
    lv_label_set_text_fmt(subtitle, "LVGL v%d.%d  ·  %dx%d  ·  GT911 Touch",
                          LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LCD_HOR_RES, LCD_VER_RES);
    lv_obj_set_style_text_font(subtitle, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(subtitle, lv_color_hex(0x9AA0A6), 0);
    lv_obj_align(subtitle, LV_ALIGN_TOP_MID, 0, 56);

    // ---- Karte: Button + Zähler ----
    lv_obj_t *card_btn = lv_obj_create(scr);
    lv_obj_set_size(card_btn, 220, 150);
    lv_obj_align(card_btn, LV_ALIGN_LEFT_MID, 30, 20);
    lv_obj_set_style_bg_color(card_btn, lv_color_hex(0x1F2630), 0);
    lv_obj_set_style_radius(card_btn, 12, 0);
    lv_obj_set_style_border_width(card_btn, 0, 0);

    lv_obj_t *btn = lv_button_create(card_btn);
    lv_obj_set_size(btn, 180, 56);
    lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 16);
    lv_obj_t *btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, "Tippen!");
    lv_obj_center(btn_label);

    lv_obj_t *count_label = lv_label_create(card_btn);
    lv_label_set_text(count_label, "Klicks: 0");
    lv_obj_set_style_text_font(count_label, &lv_font_montserrat_16, 0);
    lv_obj_align(count_label, LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED, count_label);

    // ---- Karte: Temperatur vom Nano 33 BLE (Slider -20..+20 °C + Arc) ----
    lv_obj_t *card_temp = lv_obj_create(scr);
    lv_obj_set_size(card_temp, 300, 150);
    lv_obj_align_to(card_temp, card_btn, LV_ALIGN_OUT_RIGHT_MID, 20, 0);
    lv_obj_set_style_bg_color(card_temp, lv_color_hex(0x1F2630), 0);
    lv_obj_set_style_radius(card_temp, 12, 0);
    lv_obj_set_style_border_width(card_temp, 0, 0);

    lv_obj_t *temp_title = lv_label_create(card_temp);
    lv_label_set_text(temp_title, "Temperatur (Nano 33 BLE)");
    lv_obj_set_style_text_font(temp_title, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(temp_title, lv_color_hex(0x9AA0A6), 0);
    lv_obj_align(temp_title, LV_ALIGN_TOP_MID, 0, 8);

    s_temp_arc = lv_arc_create(card_temp);
    lv_obj_set_size(s_temp_arc, 80, 80);
    lv_obj_align(s_temp_arc, LV_ALIGN_LEFT_MID, 14, 10);
    lv_arc_set_rotation(s_temp_arc, 135);
    lv_arc_set_bg_angles(s_temp_arc, 0, 270);
    lv_arc_set_range(s_temp_arc, TEMP_SLIDER_MIN, TEMP_SLIDER_MAX);
    lv_arc_set_value(s_temp_arc, 0);

    s_temp_label = lv_label_create(s_temp_arc);
    lv_label_set_text(s_temp_label, "--.- °C");
    lv_obj_center(s_temp_label);

    s_temp_slider = lv_slider_create(card_temp);
    lv_obj_set_width(s_temp_slider, 150);
    lv_obj_align(s_temp_slider, LV_ALIGN_RIGHT_MID, -14, 10);
    lv_slider_set_range(s_temp_slider, TEMP_SLIDER_MIN, TEMP_SLIDER_MAX);
    lv_slider_set_value(s_temp_slider, 0, LV_ANIM_OFF);
    lv_obj_add_event_cb(s_temp_slider, temp_slider_event_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    // ---- Karte: Backlight-Schalter ----
    lv_obj_t *card_sw = lv_obj_create(scr);
    lv_obj_set_size(card_sw, 200, 150);
    lv_obj_align_to(card_sw, card_temp, LV_ALIGN_OUT_RIGHT_MID, 20, 0);
    lv_obj_set_style_bg_color(card_sw, lv_color_hex(0x1F2630), 0);
    lv_obj_set_style_radius(card_sw, 12, 0);
    lv_obj_set_style_border_width(card_sw, 0, 0);

    lv_obj_t *sw = lv_switch_create(card_sw);
    lv_obj_align(sw, LV_ALIGN_TOP_MID, 0, 20);
    lv_obj_add_state(sw, LV_STATE_CHECKED);  // Backlight startet an
    lv_obj_add_event_cb(sw, backlight_switch_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    lv_obj_t *sw_label = lv_label_create(card_sw);
    lv_label_set_text(sw_label, "Backlight");
    lv_obj_set_style_text_font(sw_label, &lv_font_montserrat_16, 0);
    lv_obj_align(sw_label, LV_ALIGN_BOTTOM_MID, 0, -18);

    // ---- Touch-Status unten ----
    s_touch_label = lv_label_create(scr);
    lv_label_set_text(s_touch_label, "Touch: keine Berührung");
    lv_obj_set_style_text_font(s_touch_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_touch_label, lv_color_hex(0x80CBC4), 0);
    lv_obj_align(s_touch_label, LV_ALIGN_BOTTOM_MID, 0, -24);

    lv_timer_create(touch_label_timer_cb, 100, nullptr);
}
