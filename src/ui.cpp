#include "ui.h"
#include "display.h"
#include "lvgl.h"
#include <Arduino.h>

// Von EEZ Studio generiert (esp32-s3-touch-lcd-43-gui.eez-project -> src/eez_ui):
// objects.<identifier> je Widget, ui_init()/ui_tick()/loadScreen().
// Vorhandene Objekte siehe screens.h (main, tabview, tab_main, tab_lage,
// tab_tank, tab_konfig, title, card_temp, temp_title, temp_label,
// temp_slider, card_sw, backlight_switch).
#include "eez_ui/ui.h"

static Display *s_display = nullptr;

// ---------- Temperatur-Slider (Werte vom Nano 33 BLE per I2C) ----------
// Bereich -20,0..+40,0 °C in 0,1-°C-Schritten (int32 in Zehnteln)
#define TEMP_SLIDER_MIN (-200)
#define TEMP_SLIDER_MAX (400)

static void set_temp_widgets(int32_t tenths)
{
    if (tenths < TEMP_SLIDER_MIN) tenths = TEMP_SLIDER_MIN;
    if (tenths > TEMP_SLIDER_MAX) tenths = TEMP_SLIDER_MAX;
    lv_slider_set_value(objects.temp_slider, tenths, LV_ANIM_OFF);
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

// ---------- Wassertank (Tab "Tank") ----------
// Die Tank-Widgets entstehen hier im Code (nicht in EEZ Studio), weil
// Wasserstand und Schwappen pro Frame neu gezeichnet werden müssen.
// Eltern-Objekt ist objects.tab_tank aus dem EEZ-generierten Code — die
// Darstellung überlebt so auch ein neu generiertes screens.c, solange die
// Object-ID "tab_tank" im EEZ-Projekt besteht.
// Der Tab "Tank" enthält eine Unter-Tabview mit zwei Seiten:
//   "Tank"   — die Tank-Anzeige (Füllstand + Schwappen aus den Lagedaten)
//   "Tanken" — Nachfüll-Animation: Tropfen fallen von oben, jeder Aufprall
//              lässt den Wasserspiegel steigen (Endlos-Loop, Demo)
// Gespeist wird die Tank-Anzeige über ui_set_tank_level()/ui_set_tank_motion().

#define TANK_FRAME_X       260
#define TANK_FRAME_Y       70
#define TANK_FRAME_W       240
#define TANK_FRAME_H       280
#define TANK_BORDER        5
#define TANK_RADIUS        20     // Radius der runden Außenecken in px
#define TANK_RADIUS_INNER  (TANK_RADIUS - TANK_BORDER) // Innenradius der Wand-Kurve
#define TANK_MAX_TILT_DEG  15.0f  // begrenzter Oberflächen-Winkel
#define TANK_SPRING_K      0.05f  // 0.10 Federkonstante pro Update (~30 Hz)
#define TANK_SPRING_D      0.10f  // 0.15 Dämpfung pro Update (~30 Hz)
#define TANK_WAVE_STRIP    3      // Breite eines Wassersäulen-Streifens in px
#define TANK_WAVE_GAIN     20.0f  // 10 px Amplitude pro (Grad/Update) Schwapp-Tempo
#define TANK_WAVE_MAX      20.0f   // 9 Amplituden-Begrenzung in px
#define TANK_WAVE_K1       0.0524f // Wellenzahl 2π/120 px
#define TANK_WAVE_K2       0.0938f // Wellenzahl 2π/67 px
#define TANK_MOTION_DEADBAND_DEG 0.1f // Tote Zone gegen IMU-Zittern (Tank-Grad)
#define TANK_ROLL_EMA_ALPHA 0.15f // 0.25 Glättung der Lage-Werte (bei ~20 Hz Aufruf)
#define TANK_REST_HOLD_MS  10000   // Nachschwingzeit in ms, bevor das Wasser ganz ruhigt
#define TANK_WAVE_KICK_MIN   8.0f  // Mindest-Wellenamplitude pro Lage-Impuls in px
#define TANK_WAVE_KICK_GAIN  8.0f  // zusätzliche px Wellenamplitude pro Grad Änderung

// ---------- Tanken (Unter-Tab): Nachfüll-Animation ----------
#define REFILL_DROP_COUNT     6      // gleichzeitig fallende Tropfen
#define REFILL_DROP_SIZE      10     // Tropfen-Durchmesser in px
#define REFILL_GRAVITY        0.12f  // Fallbeschleunigung in px pro Update² (~30 Hz)
#define REFILL_FILL_PER_DROP  1.5f   // Füllstand-Zuwachs pro Aufprall in %
#define REFILL_START_FILL     15.0f  // Füllstand beim (Neu-)Start der Animation
#define REFILL_FULL_PAUSE_MS  3000   // Pause bei 100 %, dann Neustart
#define REFILL_WAVE_KICK      5.0f   // Wellenamplitude pro Tropfen-Aufprall in px
#define REFILL_WAVE_MAX       12.0f  // Wellenamplitude-Begrenzung in px

static lv_obj_t *s_tank_water = nullptr;
static lv_obj_t *s_tank_level_value = nullptr;
static lv_obj_t *s_tank_tilt_value = nullptr;
static lv_obj_t *s_tank_demo_hint = nullptr;

static float s_fill = 50.0f;        // geglätteter Füllstand in %
static float s_fill_target = 50.0f;
static float s_tilt = 0.0f;         // Oberflächen-Winkel in Grad (+ = rechts tiefer)
static float s_tilt_vel = 0.0f;
static float s_tilt_target = 0.0f;
static bool s_tank_demo = true;     // Demo-Schwappen, bis echte Lagedaten eintreffen
static float s_wave_amp = 0.0f;    // aktuelle Wellenamplitude in px
static float s_wave_phase1 = 0.0f;  // Phase Welle 1 (läuft nach rechts)
static float s_wave_phase2 = 0.0f;  // Phase Welle 2 (läuft nach links)
static float s_roll_filtered = 0.0f; // geglätteter Lage-Wert (EMA)
static bool s_tank_rest = false;    // true: Wasser ruht, kein Neuzeichnen
static uint32_t s_calm_since = 0;   // Beginn der ruhigen Phase (0 = keine)

// Unter-Tabview im Tab "Tank" (Index 0 = "Tank", Index 1 = "Tanken")
static lv_obj_t *s_sub_tabview = nullptr;

// Tanken-Animation: eigener Tank mit eigenem Füllstand und eigenen Tropfen
static lv_obj_t *s_refill_water = nullptr;
static lv_obj_t *s_refill_level_value = nullptr;
static float s_refill_fill = REFILL_START_FILL;
static float s_refill_wave_amp = 0.0f;
static float s_refill_ph1 = 0.0f;
static float s_refill_ph2 = 0.0f;
static uint32_t s_refill_full_since = 0;  // Beginn der Voll-Pause (0 = keine)
typedef struct { float x, y, vy; bool active; } RefillDrop;
static RefillDrop s_drops[REFILL_DROP_COUNT];

static lv_obj_t *tank_label(lv_obj_t *parent, const char *txt, int32_t x, int32_t y,
                            const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, txt);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

// Oberflächenhöhe (absolute y-Koordinate) an Position xrel (0..w) im Tank:
// Neigungs-Gerade + zwei gegenläufig laufende Sinuswellen, auf den Tank
// begrenzt (vereinfacht: kein Überlaufen simuliert). Wird von beiden Tanks
// (Tank-Anzeige und Tanken-Animation) gemeinsam genutzt.
static float tank_surface_y(const lv_area_t *coords, float xrel, float fill,
                            float tilt_deg, float wave_amp, float ph1, float ph2)
{
    int32_t w = coords->x2 - coords->x1 + 1;
    int32_t h = coords->y2 - coords->y1 + 1;
    float base = coords->y2 - (fill / 100.0f) * h
               + tanf(tilt_deg * (float)M_PI / 180.0f) * (xrel - w / 2.0f);
    float wave = wave_amp * (0.7f * sinf(xrel * TANK_WAVE_K1 - ph1)
                           + 0.3f * sinf(xrel * TANK_WAVE_K2 + ph2));
    float y = base + wave;
    if (y < coords->y1) y = coords->y1;
    if (y > coords->y2) y = coords->y2;
    return y;
}

// Obere/untere y-Grenze (absolut) der runden Wand-Ecken an Position xrel
// (0..w-1, relativ zum Innenraum): Kreisbogen mit Radius TANK_RADIUS_INNER.
// Außerhalb der Ecken gilt die volle Höhe.
static void tank_wall_limits(const lv_area_t *coords, float xrel, float *top_abs, float *bot_abs)
{
    int32_t w = coords->x2 - coords->x1 + 1;
    int32_t h = coords->y2 - coords->y1 + 1;
    const float r = (float)TANK_RADIUS_INNER;
    float top_rel = 0.0f;
    float bot_rel = (float)(h - 1);
    float dx = 0.0f;
    if (xrel < r) dx = r - xrel;
    else if (xrel > (w - 1) - r) dx = xrel - ((w - 1) - r);
    if (dx > 0.0f && dx < r) {
        float dy = sqrtf(r * r - dx * dx);
        top_rel = r - dy;              // obere Wand-Kurve
        bot_rel = (float)(h - 1 - r) + dy;  // untere Wand-Kurve
    }
    *top_abs = coords->y1 + top_rel;
    *bot_abs = coords->y1 + bot_rel;
}

// Gemeinsame Zeichenroutine für beide Tanks: vertikale Streifen von der
// (gewellten) Oberfläche bis zum Tankboden plus helle Oberflächen-Polylinie.
// Läuft auf LV_EVENT_DRAW_MAIN, nachdem der (transparente) eigene Hintergrund
// des Objekts gezeichnet wurde; Draw-Tasks werden automatisch auf den
// Clip-Bereich beschnitten.
static void tank_draw_water(lv_event_t *e, float fill, float tilt_deg,
                            float wave_amp, float ph1, float ph2)
{
    lv_obj_t *obj = lv_event_get_current_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    if (layer == nullptr || fill <= 0.5f) return;

    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    int32_t w = coords.x2 - coords.x1 + 1;

    lv_draw_rect_dsc_t rect_dsc;
    lv_draw_rect_dsc_init(&rect_dsc);
    rect_dsc.base.layer = layer;
    rect_dsc.bg_color = lv_color_hex(0x1E88E5);
    rect_dsc.bg_opa = LV_OPA_COVER;

    // Stützpunkte der Oberflächenlinie (ein Punkt pro Streifenkante + Endpunkt)
    static lv_point_precise_t line_pts[TANK_FRAME_W / TANK_WAVE_STRIP + 2];
    uint32_t pt_cnt = 0;

    for (int32_t x = 0; x < w; x += TANK_WAVE_STRIP) {
        int32_t x2 = LV_MIN(x + TANK_WAVE_STRIP - 1, w - 1);
        float xc = (x + x2) / 2.0f;
        float ysurf = tank_surface_y(&coords, xc, fill, tilt_deg, wave_amp, ph1, ph2);
        // an den runden Ecken an der Wand-Kurve begrenzen
        float wall_top, wall_bot;
        tank_wall_limits(&coords, xc, &wall_top, &wall_bot);
        float y_top = LV_MAX(ysurf, wall_top);
        float y_bot = LV_MIN((float)coords.y2, wall_bot);
        lv_area_t a;
        a.x1 = coords.x1 + x;
        a.x2 = coords.x1 + x2;
        a.y1 = (int32_t)lroundf(y_top);
        a.y2 = (int32_t)lroundf(y_bot);
        if (a.y1 <= a.y2) {
            lv_draw_rect(layer, &rect_dsc, &a);
        }
        float yl = tank_surface_y(&coords, (float)x, fill, tilt_deg, wave_amp, ph1, ph2);
        float wtop, wbot;
        tank_wall_limits(&coords, (float)x, &wtop, &wbot);
        if (yl < wtop) yl = wtop;
        line_pts[pt_cnt].x = coords.x1 + x;
        line_pts[pt_cnt].y = (lv_value_precise_t)lroundf(yl);
        pt_cnt++;
    }
    float yl_end = tank_surface_y(&coords, (float)(w - 1), fill, tilt_deg, wave_amp, ph1, ph2);
    float wtop_end, wbot_end;
    tank_wall_limits(&coords, (float)(w - 1), &wtop_end, &wbot_end);
    if (yl_end < wtop_end) yl_end = wtop_end;
    line_pts[pt_cnt].x = coords.x2;
    line_pts[pt_cnt].y = (lv_value_precise_t)lroundf(yl_end);
    pt_cnt++;

    // helle Oberflächenlinie macht Wellen und Schwappen sichtbar
    lv_draw_line_dsc_t line_dsc;
    lv_draw_line_dsc_init(&line_dsc);
    line_dsc.base.layer = layer;
    line_dsc.color = lv_color_hex(0x90CAF9);
    line_dsc.opa = LV_OPA_COVER;
    line_dsc.width = 2;
    line_dsc.points = line_pts;
    line_dsc.point_cnt = pt_cnt;
    lv_draw_line(layer, &line_dsc);
}

// Tank-Anzeige: Wasser aus den globalen Tank-Zustandswerten
static void tank_water_draw_cb(lv_event_t *e)
{
    tank_draw_water(e, s_fill, s_tilt, s_wave_amp, s_wave_phase1, s_wave_phase2);
}

// Tanken-Tank: Wasser aus dem Refill-Zustand plus fallende Tropfen
static void refill_water_draw_cb(lv_event_t *e)
{
    tank_draw_water(e, s_refill_fill, 0.0f, s_refill_wave_amp, s_refill_ph1, s_refill_ph2);

    lv_obj_t *obj = lv_event_get_current_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    if (layer == nullptr) return;

    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);

    // Tropfen als kleine Kreise (Rechteck mit Radius = halber Größe)
    lv_draw_rect_dsc_t drop_dsc;
    lv_draw_rect_dsc_init(&drop_dsc);
    drop_dsc.base.layer = layer;
    drop_dsc.bg_color = lv_color_hex(0xBBDEFB);
    drop_dsc.bg_opa = LV_OPA_COVER;
    drop_dsc.radius = REFILL_DROP_SIZE / 2;

    for (int i = 0; i < REFILL_DROP_COUNT; i++) {
        if (!s_drops[i].active || s_drops[i].y < 0) continue;
        lv_area_t a;
        a.x1 = coords.x1 + (int32_t)lroundf(s_drops[i].x);
        a.y1 = coords.y1 + (int32_t)lroundf(s_drops[i].y);
        a.x2 = a.x1 + REFILL_DROP_SIZE - 1;
        a.y2 = a.y1 + REFILL_DROP_SIZE - 1;
        lv_draw_rect(layer, &drop_dsc, &a);
    }
}

// Erzeugt Tankrahmen + Wasser-Objekt (transparent, Inhalt kommt aus dem
// übergebenen Draw-Callback) und gibt das Wasser-Objekt zurück.
// Die runden Außenecken werden rechnerisch in tank_draw_water() an der
// Wand-Kurve begrenzt — bewusst OHNE clip_conner: Dessen Layer-/Maskenpfad
// vertiefte den Render-Stack so stark, dass der Loop-Task überlief
// (Stack canary watchpoint, Guru Meditation).
static lv_obj_t *tank_frame_create(lv_obj_t *parent, lv_event_cb_t draw_cb)
{
    lv_obj_t *frame = lv_obj_create(parent);
    lv_obj_set_pos(frame, TANK_FRAME_X, TANK_FRAME_Y);
    lv_obj_set_size(frame, TANK_FRAME_W, TANK_FRAME_H);
    lv_obj_set_style_bg_color(frame, lv_color_hex(0x0E141B), 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(frame, lv_color_hex(0x9AA0A6), 0);
    lv_obj_set_style_border_width(frame, TANK_BORDER, 0);
    lv_obj_set_style_radius(frame, TANK_RADIUS, 0);   // runde Außenecken
    lv_obj_set_style_pad_all(frame, 0, 0);
    lv_obj_set_flag(frame, LV_OBJ_FLAG_CLICKABLE, false);

    lv_obj_t *water = lv_obj_create(frame);
    lv_obj_set_pos(water, 0, 0);
    lv_obj_set_size(water, TANK_FRAME_W - 2 * TANK_BORDER, TANK_FRAME_H - 2 * TANK_BORDER);
    lv_obj_set_style_bg_opa(water, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(water, 0, 0);
    lv_obj_set_style_pad_all(water, 0, 0);
    lv_obj_set_flag(water, LV_OBJ_FLAG_CLICKABLE, false);
    lv_obj_add_event_cb(water, draw_cb, LV_EVENT_DRAW_MAIN, nullptr);
    return water;
}

// Zweiter Unter-Tab "Tanken": Tank mit Nachfüll-Animation
static void refill_ui_create(lv_obj_t *tab)
{
    lv_obj_t *title = tank_label(tab, "Tanken", 0, 0, &lv_font_montserrat_28, 0xE8EAED);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    s_refill_water = tank_frame_create(tab, refill_water_draw_cb);

    // Skala links am Tank
    tank_label(tab, "100 %", TANK_FRAME_X - 64, TANK_FRAME_Y, &lv_font_montserrat_14, 0x9AA0A6);
    tank_label(tab, "50 %", TANK_FRAME_X - 64, TANK_FRAME_Y + TANK_FRAME_H / 2 - 9, &lv_font_montserrat_14, 0x9AA0A6);
    tank_label(tab, "0 %", TANK_FRAME_X - 64, TANK_FRAME_Y + TANK_FRAME_H - 18, &lv_font_montserrat_14, 0x9AA0A6);

    // rechte Spalte: Füllstand + Hinweis
    const int32_t rx = TANK_FRAME_X + TANK_FRAME_W + 28;
    tank_label(tab, "Füllstand", rx, TANK_FRAME_Y + 36, &lv_font_montserrat_14, 0x9AA0A6);
    s_refill_level_value = tank_label(tab, "15 %", rx, TANK_FRAME_Y + 56, &lv_font_montserrat_28, 0xFFFFFF);
    tank_label(tab, "(Demo-Animation)", rx, TANK_FRAME_Y + 116, &lv_font_montserrat_14, 0x9AA0A6);
}

static void tank_ui_create()
{
    // Unter-Tabview im Tab "Tank": "Tank" (bisherige Anzeige) und "Tanken"
    // (Nachfüll-Animation). Das Seiten-Padding des Themes wird auf 0 gesetzt,
    // damit die absoluten Positionen weiter passen.
    s_sub_tabview = lv_tabview_create(objects.tab_tank);
    lv_obj_set_pos(s_sub_tabview, 0, 0);
    lv_obj_set_size(s_sub_tabview, LV_PCT(100), LV_PCT(100));
    lv_tabview_set_tab_bar_position(s_sub_tabview, LV_DIR_TOP);
    lv_tabview_set_tab_bar_size(s_sub_tabview, 36);
    lv_obj_t *tab = lv_tabview_add_tab(s_sub_tabview, "Tank");
    lv_obj_t *tab_refill = lv_tabview_add_tab(s_sub_tabview, "Tanken");
    lv_obj_set_style_pad_all(tab, 0, 0);
    lv_obj_set_style_pad_all(tab_refill, 0, 0);

    lv_obj_t *title = tank_label(tab, "Wassertank", 0, 0, &lv_font_montserrat_28, 0xE8EAED);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    // Tankrahmen + Wasser (Innenraum = Zeichenfläche des Wassers)
    s_tank_water = tank_frame_create(tab, tank_water_draw_cb);

    // Skala links am Tank
    tank_label(tab, "100 %", TANK_FRAME_X - 64, TANK_FRAME_Y, &lv_font_montserrat_14, 0x9AA0A6);
    tank_label(tab, "50 %", TANK_FRAME_X - 64, TANK_FRAME_Y + TANK_FRAME_H / 2 - 9, &lv_font_montserrat_14, 0x9AA0A6);
    tank_label(tab, "0 %", TANK_FRAME_X - 64, TANK_FRAME_Y + TANK_FRAME_H - 18, &lv_font_montserrat_14, 0x9AA0A6);

    // rechte Spalte: Füllstand + Neigung
    const int32_t rx = TANK_FRAME_X + TANK_FRAME_W + 28;
    tank_label(tab, "Füllstand", rx, TANK_FRAME_Y + 36, &lv_font_montserrat_14, 0x9AA0A6);
    s_tank_level_value = tank_label(tab, "50 %", rx, TANK_FRAME_Y + 56, &lv_font_montserrat_28, 0xFFFFFF);
    tank_label(tab, "Neigung", rx, TANK_FRAME_Y + 116, &lv_font_montserrat_14, 0x9AA0A6);
    s_tank_tilt_value = tank_label(tab, "+0.0 °", rx, TANK_FRAME_Y + 136, &lv_font_montserrat_28, 0xFFFFFF);
    s_tank_demo_hint = tank_label(tab, "(Demo-Werte)", rx, TANK_FRAME_Y + 186, &lv_font_montserrat_14, 0x9AA0A6);

    // Zweiter Unter-Tab: Tanken-Animation
    refill_ui_create(tab_refill);
}

// Physik/Animation des Tanks, aus ui_task() aufgerufen (auf ~30 Hz gedrosselt).
static void tank_update()
{
    static uint32_t last_update = 0;
    uint32_t now = millis();
    if (now - last_update < 33) return;
    last_update = now;

    if (s_tank_demo) {
        // Demo: überlagerte Sinus-Bewegung als simulierte "Bewegung des Arduino"
        float t = now / 1000.0f;
        s_tilt_target = 7.0f * sinf(t * 1.7f) + 3.0f * sinf(t * 0.6f + 1.3f);
    }

    // Feder-Dämpfer: die Oberfläche schwingt mit Überschwingen zum Zielwinkel
    s_tilt_vel += (s_tilt_target - s_tilt) * TANK_SPRING_K - s_tilt_vel * TANK_SPRING_D;
    s_tilt += s_tilt_vel;
    if (s_tilt > TANK_MAX_TILT_DEG) { s_tilt = TANK_MAX_TILT_DEG; s_tilt_vel = 0; }
    if (s_tilt < -TANK_MAX_TILT_DEG) { s_tilt = -TANK_MAX_TILT_DEG; s_tilt_vel = 0; }

    // Füllstand weich nachführen
    s_fill += (s_fill_target - s_fill) * 0.10f;

    // Ruhe-Erkennung mit Nachschwingzeit: Erst wenn die Schwapp-Energie
    // TANK_REST_HOLD_MS lang kontinuierlich unter den Schwellen liegt,
    // steht das Wasser ganz still. Das verhindert vorzeitiges Einfrieren
    // an Oszillations-Nulldurchgängen und gibt dem Wasser eine sichtbare
    // Ausklingzeit. Der Demo-Modus animiert immer.
    bool calm = !s_tank_demo
             && fabsf(s_tilt_vel) <= 0.03f
             && fabsf(s_tilt_target - s_tilt) <= 0.1f
             && fabsf(s_fill_target - s_fill) <= 0.1f;
    if (!calm) {
        // aktive Bewegung: Wellen aus dem Schwapp-Tempo
        s_calm_since = 0;
        s_tank_rest = false;
        // Wellen: Amplitude folgt dem Schwapp-Tempo, Phasen laufen
        // gegenläufig (Interferenzbild).
        float amp_target = TANK_WAVE_GAIN * fabsf(s_tilt_vel);
        if (amp_target > TANK_WAVE_MAX) amp_target = TANK_WAVE_MAX;
        s_wave_amp += (amp_target - s_wave_amp) * 0.10f;
        s_wave_phase1 += 0.22f;
        s_wave_phase2 -= 0.15f;
        if (s_fill > 0.5f) {
            lv_obj_invalidate(s_tank_water);   // auf inaktivem Tab ein No-op
        }
    } else if (!s_tank_rest) {
        // Nachschwingzeit: die Wellen klingen allmählich aus, bevor das
        // Wasser endgültig zur Ruhe kommt.
        if (s_calm_since == 0) s_calm_since = now;
        if (now - s_calm_since >= TANK_REST_HOLD_MS) {
            s_tank_rest = true;
            s_wave_amp = 0.0f;
            lv_obj_invalidate(s_tank_water);   // letzter Frame: ruhige Fläche
        } else {
            s_wave_amp += (0.0f - s_wave_amp) * 0.03f;
            s_wave_phase1 += 0.22f;
            s_wave_phase2 -= 0.15f;
            if (s_fill > 0.5f && s_wave_amp > 0.05f) {
                lv_obj_invalidate(s_tank_water);
            }
        }
    }

    // Labels nur bei Änderung aktualisieren (kein Dauer-Neuzeichnen in Ruhe)
    static uint32_t last_label = 0;
    static int last_fill_int = -1;
    static int32_t last_tenths = 0x7FFFFFFF;
    if (now - last_label >= 200) {
        last_label = now;
        int fill_int = (int)lroundf(s_fill);
        int32_t tenths = (int32_t)lroundf(s_tilt * 10.0f);
        if (fill_int != last_fill_int) {
            last_fill_int = fill_int;
            lv_label_set_text_fmt(s_tank_level_value, "%d %%", fill_int);
        }
        if (tenths != last_tenths) {
            last_tenths = tenths;
            lv_label_set_text_fmt(s_tank_tilt_value, "%s%d.%d °",
                                  tenths < 0 ? "-" : "+",
                                  (int)abs(tenths / 10), (int)abs(tenths % 10));
        }
    }
}

// Tanken-Animation: Tropfen fallen von oben in den Tank, jeder Aufprall
// lässt den Wasserspiegel steigen und erzeugt Wellen. Läuft nur, wenn der
// Unter-Tab "Tanken" (Index 1) aktiv ist; bei 100 % folgt eine Pause und
// dann ein Neustart (Endlos-Loop). Aus ui_task() aufgerufen (~30 Hz).
static void refill_update(uint32_t now)
{
    static uint32_t last_update = 0;
    if (now - last_update < 33) return;
    last_update = now;

    if (s_sub_tabview == nullptr || s_refill_water == nullptr) return;
    if (lv_tabview_get_tab_active(s_sub_tabview) != 1) return;  // nur bei sichtbarem "Tanken"

    lv_area_t coords;
    lv_obj_get_coords(s_refill_water, &coords);
    int32_t w = coords.x2 - coords.x1 + 1;
    int32_t h = coords.y2 - coords.y1 + 1;

    // Voll-Pause und Neustart der Animation
    if (s_refill_fill >= 100.0f) {
        if (s_refill_full_since == 0) {
            s_refill_full_since = now;
            for (int i = 0; i < REFILL_DROP_COUNT; i++) s_drops[i].active = false;
        }
        if (now - s_refill_full_since >= REFILL_FULL_PAUSE_MS) {
            s_refill_fill = REFILL_START_FILL;
            s_refill_full_since = 0;
        }
        s_refill_wave_amp += (0.0f - s_refill_wave_amp) * 0.03f;
        s_refill_ph1 += 0.22f;
        s_refill_ph2 -= 0.15f;
        if (s_refill_wave_amp > 0.05f) lv_obj_invalidate(s_refill_water);
        return;
    }
    s_refill_full_since = 0;

    // Tropfen: fallen mit Schwerkraft, Aufprall auf der Oberfläche
    // erhöht den Füllstand und regt Wellen an
    float surface_rel = h - (s_refill_fill / 100.0f) * h;  // y relativ zum Innenraum
    for (int i = 0; i < REFILL_DROP_COUNT; i++) {
        RefillDrop *d = &s_drops[i];
        if (!d->active) {
            // neu spawnen oberhalb des Tanks (gestaffelt, damit die
            // Tropfen nacheinander eintreffen); y < 0 ist noch unsichtbar.
            // Nicht in die runden Ecken spawnen.
            d->active = true;
            d->x = TANK_RADIUS_INNER + (float)(rand() % (w - 2 * TANK_RADIUS_INNER - REFILL_DROP_SIZE));
            d->y = -(float)(rand() % 150);
            d->vy = 0.6f;   // geringe Startgeschwindigkeit = langsamerer Fall
            continue;
        }
        d->vy += REFILL_GRAVITY;
        d->y += d->vy;
        if (d->y + REFILL_DROP_SIZE >= surface_rel) {
            d->active = false;
            s_refill_fill += REFILL_FILL_PER_DROP;
            if (s_refill_fill > 100.0f) s_refill_fill = 100.0f;
            s_refill_wave_amp += REFILL_WAVE_KICK;
            if (s_refill_wave_amp > REFILL_WAVE_MAX) s_refill_wave_amp = REFILL_WAVE_MAX;
        }
    }

    // Wellen zwischen den Aufprällen ausklingen lassen, Phasen laufen lassen
    s_refill_wave_amp += (0.0f - s_refill_wave_amp) * 0.02f;
    s_refill_ph1 += 0.22f;
    s_refill_ph2 -= 0.15f;

    lv_obj_invalidate(s_refill_water);

    // Füllstands-Label nur bei Änderung
    static int last_fill_int = -1;
    int fill_int = (int)lroundf(s_refill_fill);
    if (fill_int != last_fill_int) {
        last_fill_int = fill_int;
        lv_label_set_text_fmt(s_refill_level_value, "%d %%", fill_int);
    }
}

// ---------- Fahrzeuglage (Tab "Lage"): Chassis-Draufsicht ----------
// Symbolische Draufsicht von oben: Boden + 4 Räder. Die Radfarbe zeigt, wie
// stark die jeweilige Ecke nach unten hängt: grün bei ~0°, gelb bei ~3°,
// rot ab ~6° Neigung. Vorzeichen-Konvention (Slave): roll > 0 = +X-Seite
// (rechts) unten, pitch > 0 = +Y-Seite (vorne) unten. Um in Waage zu stehen,
// muss die tiefe Seite ANGEHOBEN werden — das zeigt der Hinweis-Text.

#define LAGE_CHASSIS_X   180
#define LAGE_CHASSIS_Y   64
#define LAGE_CHASSIS_W   300
#define LAGE_CHASSIS_H   210
#define LAGE_WHEEL_W     36
#define LAGE_WHEEL_H     64
#define LAGE_LEVEL_DEG   1.0f  // bis hier gilt das Auto als "in Waage"
#define LAGE_HINT_DEG    0.5f  // ab hier zählt eine Achse als "tief"
#define LAGE_EMA_ALPHA   0.3f  // Glättung der Lage-Werte (~20 Hz Aufruf)

static lv_obj_t *s_wheel_fl = nullptr;
static lv_obj_t *s_wheel_fr = nullptr;
static lv_obj_t *s_wheel_rl = nullptr;
static lv_obj_t *s_wheel_rr = nullptr;
static lv_obj_t *s_lage_status = nullptr;
static lv_obj_t *s_lage_hint = nullptr;
static lv_obj_t *s_lage_nodata = nullptr;
static lv_obj_t *s_lage_roll_value = nullptr;
static lv_obj_t *s_lage_pitch_value = nullptr;
static float s_lage_roll = 0.0f;   // geglättete Lage-Werte in Grad
static float s_lage_pitch = 0.0f;
static float s_corner_fl = -1.0f;  // zuletzt gezeichnete Ecken-Neigungen
static float s_corner_fr = -1.0f;
static float s_corner_rl = -1.0f;
static float s_corner_rr = -1.0f;
static bool s_lage_has_data = false;
static bool s_lage_last_level = true;
static char s_lage_last_hint[40] = "";
static int32_t s_lage_last_roll_tenths = 0x7FFFFFFF;
static int32_t s_lage_last_pitch_tenths = 0x7FFFFFFF;
static uint32_t s_lage_last_values_ms = 0;
static lv_obj_t *s_lage_calib_feedback = nullptr;
static uint32_t s_calib_feedback_until = 0;   // 0 = kein Feedback aktiv
static void (*s_calibrate_cb)(void) = nullptr;

// Öffentlich: registriert den Callback des Kalibrier-Buttons
void ui_set_calibrate_callback(void (*cb)(void))
{
    s_calibrate_cb = cb;
}

// Button "Nullpunkt setzen": Callback aufrufen (speichert persistent) und
// kurz eine Rückmeldung anzeigen (wird in ui_set_attitude() wieder cleared)
static void lage_calib_btn_cb(lv_event_t *e)
{
    (void)e;
    if (s_calibrate_cb != nullptr) s_calibrate_cb();
    if (s_lage_calib_feedback != nullptr) {
        lv_label_set_text(s_lage_calib_feedback, "Nullpunkt gespeichert");
        s_calib_feedback_until = millis() + 2000;
    }
}

// Farbverlauf der Räder: 0° grün -> 3° gelb -> ab 6° rot
static lv_color_t lage_color(float tilt_deg)
{
    if (tilt_deg < 0.0f) tilt_deg = 0.0f;
    float r, g, b;
    if (tilt_deg <= 3.0f) {
        float k = tilt_deg / 3.0f;
        r = 0x4C + (0xFF - 0x4C) * k;   // grün -> gelb
        g = 0xAF + (0xEB - 0xAF) * k;
        b = 0x50 + (0x3B - 0x50) * k;
    } else {
        float k = (tilt_deg - 3.0f) / 3.0f;
        if (k > 1.0f) k = 1.0f;
        r = 0xFF + (0xF4 - 0xFF) * k;   // gelb -> rot
        g = 0xEB + (0x44 - 0xEB) * k;
        b = 0x3B + (0x36 - 0x3B) * k;
    }
    return lv_color_make((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

static lv_obj_t *lage_wheel(lv_obj_t *parent, int32_t x, int32_t y)
{
    lv_obj_t *w = lv_obj_create(parent);
    lv_obj_set_pos(w, x, y);
    lv_obj_set_size(w, LAGE_WHEEL_W, LAGE_WHEEL_H);
    lv_obj_set_style_radius(w, 10, 0);
    lv_obj_set_style_bg_color(w, lv_color_hex(0x4CAF50), 0);  // Start: grün
    lv_obj_set_style_bg_opa(w, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(w, 0, 0);
    lv_obj_set_style_pad_all(w, 0, 0);
    lv_obj_set_flag(w, LV_OBJ_FLAG_CLICKABLE, false);
    return w;
}

static void lage_ui_create()
{
    lv_obj_t *tab = objects.tab_lage;

    lv_obj_t *title = tank_label(tab, "Fahrzeuglage", 0, 0, &lv_font_montserrat_28, 0xE8EAED);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    // Boden (Chassis) von oben
    lv_obj_t *floor = lv_obj_create(tab);
    lv_obj_set_pos(floor, LAGE_CHASSIS_X, LAGE_CHASSIS_Y);
    lv_obj_set_size(floor, LAGE_CHASSIS_W, LAGE_CHASSIS_H);
    lv_obj_set_style_bg_color(floor, lv_color_hex(0x1F2630), 0);
    lv_obj_set_style_bg_opa(floor, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(floor, lv_color_hex(0x9AA0A6), 0);
    lv_obj_set_style_border_width(floor, 2, 0);
    lv_obj_set_style_radius(floor, 16, 0);
    lv_obj_set_style_pad_all(floor, 0, 0);
    lv_obj_set_flag(floor, LV_OBJ_FLAG_CLICKABLE, false);

    // Orientierungs-Marke: vorne ist oben im Display
    tank_label(tab, "VORNE", LAGE_CHASSIS_X + LAGE_CHASSIS_W / 2 - 32, LAGE_CHASSIS_Y - 24,
               &lv_font_montserrat_14, 0x9AA0A6);

    // 4 Räder an den Ecken (ragen seitlich etwas über den Boden hinaus)
    s_wheel_fl = lage_wheel(tab, LAGE_CHASSIS_X - 14, LAGE_CHASSIS_Y + 16);
    s_wheel_fr = lage_wheel(tab, LAGE_CHASSIS_X + LAGE_CHASSIS_W - LAGE_WHEEL_W + 14, LAGE_CHASSIS_Y + 16);
    s_wheel_rl = lage_wheel(tab, LAGE_CHASSIS_X - 14, LAGE_CHASSIS_Y + LAGE_CHASSIS_H - LAGE_WHEEL_H - 16);
    s_wheel_rr = lage_wheel(tab, LAGE_CHASSIS_X + LAGE_CHASSIS_W - LAGE_WHEEL_W + 14,
                            LAGE_CHASSIS_Y + LAGE_CHASSIS_H - LAGE_WHEEL_H - 16);

    // Rechte Spalte: Status, Anhebe-Hinweis, Rohwerte
    const int32_t rx = LAGE_CHASSIS_X + LAGE_CHASSIS_W + 40;
    s_lage_status = tank_label(tab, "In Waage", rx, LAGE_CHASSIS_Y + 20, &lv_font_montserrat_28, 0x4CAF50);
    s_lage_hint = tank_label(tab, "", rx, LAGE_CHASSIS_Y + 62, &lv_font_montserrat_16, 0xE8EAED);
    s_lage_roll_value = tank_label(tab, "X: +0.0 °", rx, LAGE_CHASSIS_Y + 110, &lv_font_montserrat_14, 0x9AA0A6);
    s_lage_pitch_value = tank_label(tab, "Y: +0.0 °", rx, LAGE_CHASSIS_Y + 132, &lv_font_montserrat_14, 0x9AA0A6);
    s_lage_nodata = tank_label(tab, "(keine Lagedaten)", rx, LAGE_CHASSIS_Y + 170, &lv_font_montserrat_14, 0x9AA0A6);

    // Kalibrier-Button + Feedback-Label darunter
    lv_obj_t *btn = lv_button_create(tab);
    lv_obj_set_pos(btn, rx, LAGE_CHASSIS_Y + 200);
    lv_obj_set_size(btn, 220, 48);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x2196F3), 0);
    lv_obj_set_style_radius(btn, 8, 0);
    lv_obj_add_event_cb(btn, lage_calib_btn_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, "Nullpunkt setzen");
    lv_obj_center(btn_label);
    lv_obj_set_style_text_color(btn_label, lv_color_hex(0xFFFFFF), 0);

    s_lage_calib_feedback = tank_label(tab, "", rx, LAGE_CHASSIS_Y + 254,
                                       &lv_font_montserrat_14, 0x4CAF50);
}

// Ecken-Neigung: Summe der nach unten zeigenden Beiträge.
// side_down > 0 = diese Seite hängt unten, fb_down > 0 = vorne/hinten hängt unten.
static float lage_corner_tilt(float side_down, float fb_down)
{
    float t = 0.0f;
    if (side_down > 0.0f) t += side_down;
    if (fb_down > 0.0f) t += fb_down;
    return t;
}

void ui_set_attitude(float roll_deg, float pitch_deg)
{
    if (s_lage_status == nullptr) return;

    // Glättung gegen IMU-Zittern
    s_lage_roll += (roll_deg - s_lage_roll) * LAGE_EMA_ALPHA;
    s_lage_pitch += (pitch_deg - s_lage_pitch) * LAGE_EMA_ALPHA;

    if (!s_lage_has_data) {
        s_lage_has_data = true;
        lv_obj_set_flag(s_lage_nodata, LV_OBJ_FLAG_HIDDEN, true);
    }

    // Ecken-Neigungen: vorne = +Y (pitch > 0 = vorne unten),
    // rechts = +X (roll > 0 = rechts unten)
    float fl = lage_corner_tilt(-s_lage_roll,  s_lage_pitch);
    float fr = lage_corner_tilt( s_lage_roll,  s_lage_pitch);
    float rl = lage_corner_tilt(-s_lage_roll, -s_lage_pitch);
    float rr = lage_corner_tilt( s_lage_roll, -s_lage_pitch);

    // Radfarben nur bei nennenswerter Änderung neu setzen
    if (fabsf(fl - s_corner_fl) > 0.05f) {
        s_corner_fl = fl;
        lv_obj_set_style_bg_color(s_wheel_fl, lage_color(fl), 0);
    }
    if (fabsf(fr - s_corner_fr) > 0.05f) {
        s_corner_fr = fr;
        lv_obj_set_style_bg_color(s_wheel_fr, lage_color(fr), 0);
    }
    if (fabsf(rl - s_corner_rl) > 0.05f) {
        s_corner_rl = rl;
        lv_obj_set_style_bg_color(s_wheel_rl, lage_color(rl), 0);
    }
    if (fabsf(rr - s_corner_rr) > 0.05f) {
        s_corner_rr = rr;
        lv_obj_set_style_bg_color(s_wheel_rr, lage_color(rr), 0);
    }

    // Status "in Waage" + Hinweis, welche Seite angehoben werden muss
    float max_corner = LV_MAX(LV_MAX(fl, fr), LV_MAX(rl, rr));
    bool level = max_corner < LAGE_LEVEL_DEG;
    if (level != s_lage_last_level) {
        s_lage_last_level = level;
        lv_label_set_text(s_lage_status, level ? "In Waage" : "Nicht in Waage");
        lv_obj_set_style_text_color(s_lage_status,
                                    lv_color_hex(level ? 0x4CAF50 : 0xF44336), 0);
    }

    char hint[40] = "";
    if (!level) {
        bool front_low = s_lage_pitch > LAGE_HINT_DEG;
        bool rear_low = s_lage_pitch < -LAGE_HINT_DEG;
        bool right_low = s_lage_roll > LAGE_HINT_DEG;
        bool left_low = s_lage_roll < -LAGE_HINT_DEG;
        const char *fb = front_low ? "vorne" : (rear_low ? "hinten" : "");
        const char *lr = right_low ? "rechts" : (left_low ? "links" : "");
        if (fb[0] != '\0' && lr[0] != '\0') snprintf(hint, sizeof(hint), "%s %s anheben", fb, lr);
        else if (fb[0] != '\0') snprintf(hint, sizeof(hint), "%s anheben", fb);
        else if (lr[0] != '\0') snprintf(hint, sizeof(hint), "%s anheben", lr);
    }
    if (strcmp(hint, s_lage_last_hint) != 0) {
        strncpy(s_lage_last_hint, hint, sizeof(s_lage_last_hint) - 1);
        s_lage_last_hint[sizeof(s_lage_last_hint) - 1] = '\0';
        lv_label_set_text(s_lage_hint, hint);
    }

    // Rohwerte-Anzeige (~5 Hz, nur bei Änderung)
    uint32_t now = millis();
    if (now - s_lage_last_values_ms >= 200) {
        s_lage_last_values_ms = now;

        // Kalibrier-Feedback nach 2 s wieder ausblenden
        if (s_calib_feedback_until != 0 && now > s_calib_feedback_until) {
            s_calib_feedback_until = 0;
            lv_label_set_text(s_lage_calib_feedback, "");
        }

        int32_t rt = (int32_t)lroundf(s_lage_roll * 10.0f);
        int32_t pt = (int32_t)lroundf(s_lage_pitch * 10.0f);
        if (rt != s_lage_last_roll_tenths) {
            s_lage_last_roll_tenths = rt;
            lv_label_set_text_fmt(s_lage_roll_value, "X: %s%d.%d °",
                                  rt < 0 ? "-" : "+", (int)abs(rt / 10), (int)abs(rt % 10));
        }
        if (pt != s_lage_last_pitch_tenths) {
            s_lage_last_pitch_tenths = pt;
            lv_label_set_text_fmt(s_lage_pitch_value, "Y: %s%d.%d °",
                                  pt < 0 ? "-" : "+", (int)abs(pt / 10), (int)abs(pt % 10));
        }
    }
}

void ui_set_tank_level(float percent)
{
    if (percent < 0.0f) percent = 0.0f;
    if (percent > 100.0f) percent = 100.0f;
    s_fill_target = percent;
}

void ui_set_tank_motion(float roll_deg, float pitch_deg)
{
    (void)pitch_deg;   // reserviert für eine spätere Vorwärts/Rückwärts-Darstellung
    if (roll_deg > TANK_MAX_TILT_DEG) roll_deg = TANK_MAX_TILT_DEG;
    if (roll_deg < -TANK_MAX_TILT_DEG) roll_deg = -TANK_MAX_TILT_DEG;
    if (s_tank_demo) {
        s_tank_demo = false;
        lv_obj_set_flag(s_tank_demo_hint, LV_OBJ_FLAG_HIDDEN, true);
    }
    // EMA-Glättung gegen IMU-Zittern, danach Tote Zone: Nur nennenswerte
    // Änderungen werden zum neuen Zielwinkel (kleinere summieren sich durch
    // den Vergleich gegen den Zielwinkel auf). Ohne Lageänderung ruht das
    // Wasser vollständig (siehe tank_update()).
    s_roll_filtered += (roll_deg - s_roll_filtered) * TANK_ROLL_EMA_ALPHA;
    if (fabsf(s_roll_filtered - s_tilt_target) >= TANK_MOTION_DEADBAND_DEG) {
        float delta = fabsf(s_roll_filtered - s_tilt_target);
        s_tilt_target = s_roll_filtered;
        // Impuls-Anregung: Auch kleine Lageänderungen erzeugen starke
        // Wellen (Mindest-Amplitude plus Zuschlag pro Grad Änderung).
        // Weckt das Wasser aus der Ruhe und startet die Nachschwingzeit neu.
        float kick = TANK_WAVE_KICK_MIN + TANK_WAVE_KICK_GAIN * delta;
        if (kick > TANK_WAVE_MAX) kick = TANK_WAVE_MAX;
        if (kick > s_wave_amp) s_wave_amp = kick;
        s_tank_rest = false;
        s_calm_since = 0;
    }
}

void build_demo_ui(Display *disp, GT911 *tp)
{
    (void)tp;
    s_display = disp;

    // Screen + alle Widgets erzeugen (füllt objects.*), Screen laden
    ui_init();

    // Events an die EEZ-generierten Objekte hängen
    lv_obj_add_event_cb(objects.temp_slider, temp_slider_event_cb, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(objects.backlight_switch, backlight_switch_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    // Wassertank auf dem Tab "Tank" aufbauen (code-erzeugt, siehe oben)
    tank_ui_create();

    // Fahrzeuglage (Chassis-Draufsicht) auf dem Tab "Lage" aufbauen
    lage_ui_create();
}

void ui_task()
{
    ui_tick();
    tank_update();
    refill_update(millis());
}
