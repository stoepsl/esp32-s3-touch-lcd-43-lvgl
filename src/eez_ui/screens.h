#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Screens

enum ScreensEnum {
    _SCREEN_ID_FIRST = 1,
    SCREEN_ID_MAIN = 1,
    _SCREEN_ID_LAST = 1
};

typedef struct _objects_t {
    lv_obj_t *main;
    lv_obj_t *title;
    lv_obj_t *subtitle;
    lv_obj_t *card_btn;
    lv_obj_t *btn;
    lv_obj_t *btn_label;
    lv_obj_t *count_label;
    lv_obj_t *card_temp;
    lv_obj_t *temp_title;
    lv_obj_t *temp_arc;
    lv_obj_t *temp_label;
    lv_obj_t *temp_slider;
    lv_obj_t *card_sw;
    lv_obj_t *backlight_switch;
    lv_obj_t *sw_label;
    lv_obj_t *touch_label;
} objects_t;

extern objects_t objects;

void create_screen_main();
void tick_screen_main();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/