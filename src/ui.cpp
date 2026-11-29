#include "ui.h"
#include "display.h"
#include "gt911.h"
#include "lvgl_port.h"
#include "board_config.h"
#include "lvgl.h"

// Von EEZ Studio generiert (esp32-s3-touch-lcd-43-gui.eez-project -> src/eez_ui):
// objects.<identifier> je Widget, ui_init()/ui_tick()/loadScreen().
#include "eez_ui/ui.h"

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
// Bereich -20,0..+40,0 °C in 0,1-°C-Schritten (int32 in Zehnteln)
#define TEMP_SLIDER_MIN (-200)
#define TEMP_SLIDER_MAX (400)

static void set_temp_widgets(int32_t tenths)
{
    if (tenths < TEMP_SLIDER_MIN) tenths = TEMP_SLIDER_MIN;
    if (tenths > TEMP_SLIDER_MAX) tenths = TEMP_SLIDER_MAX;
    lv_slider_set_value(objects.temp_slider, tenths, LV_ANIM_OFF);
    lv_arc_set_value(objects.temp_arc, tenths);
    lv_label_set_text_fmt(objects.temp_label, "%d.%d °C", (int)(tenths / 10), (int)abs(tenths % 10));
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
    if (on) {
        // EXIO2 (DISP) low versetzt das ST7262 in Standby: Die Frames während
        // der Backlight-Aus-Phase wurden nicht ins Panel-GRAM übernommen.
        // Beim Einschalten komplettes Neuzeichnen anstoßen, sonst bleiben
        // Stale-/Mischbilder (LVGL zeichnet sonst nur geänderte Bereiche neu).
        lv_obj_invalidate(lv_screen_active());
    }
}

// ---------- Live-Touch-Anzeige ----------
static void touch_label_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (g_touch_point.pressed) {
        lv_label_set_text_fmt(objects.touch_label, "Touch: x = %d, y = %d", g_touch_point.x, g_touch_point.y);
    } else {
        lv_label_set_text(objects.touch_label, "Touch: keine Berührung");
    }
}

void build_demo_ui(Display *disp, GT911 *tp)
{
    (void)tp;
    s_display = disp;

    // Screen + alle Widgets erzeugen (füllt objects.*), Screen laden
    ui_init();

    // Events an die EEZ-generierten Objekte hängen
    lv_obj_add_event_cb(objects.btn, btn_event_cb, LV_EVENT_CLICKED, objects.count_label);
    lv_obj_add_event_cb(objects.temp_slider, temp_slider_event_cb, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(objects.backlight_switch, backlight_switch_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    lv_timer_create(touch_label_timer_cb, 100, nullptr);
}

void ui_task()
{
    ui_tick();
}
