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

// ---------- Slider -> Arc + Label ----------
static void slider_event_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target_obj(e);
    int32_t v = lv_slider_get_value(slider);
    lv_obj_t *arc = (lv_obj_t *)lv_event_get_user_data(e);
    lv_arc_set_value(arc, v);
    lv_obj_t *lbl = (lv_obj_t *)lv_obj_get_user_data(arc);
    lv_label_set_text_fmt(lbl, "%d %%", (int)v);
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

    // ---- Karte: Slider + Arc ----
    lv_obj_t *card_slider = lv_obj_create(scr);
    lv_obj_set_size(card_slider, 300, 150);
    lv_obj_align_to(card_slider, card_btn, LV_ALIGN_OUT_RIGHT_MID, 20, 0);
    lv_obj_set_style_bg_color(card_slider, lv_color_hex(0x1F2630), 0);
    lv_obj_set_style_radius(card_slider, 12, 0);
    lv_obj_set_style_border_width(card_slider, 0, 0);

    lv_obj_t *arc = lv_arc_create(card_slider);
    lv_obj_set_size(arc, 90, 90);
    lv_obj_align(arc, LV_ALIGN_LEFT_MID, 16, 0);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_arc_set_value(arc, 30);

    lv_obj_t *arc_label = lv_label_create(arc);
    lv_label_set_text(arc_label, "30 %");
    lv_obj_center(arc_label);
    lv_obj_set_user_data(arc, arc_label);

    lv_obj_t *slider = lv_slider_create(card_slider);
    lv_obj_set_width(slider, 160);
    lv_obj_align(slider, LV_ALIGN_RIGHT_MID, -16, 0);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, 30, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, slider_event_cb, LV_EVENT_VALUE_CHANGED, arc);

    // ---- Karte: Backlight-Schalter ----
    lv_obj_t *card_sw = lv_obj_create(scr);
    lv_obj_set_size(card_sw, 200, 150);
    lv_obj_align_to(card_sw, card_slider, LV_ALIGN_OUT_RIGHT_MID, 20, 0);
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
