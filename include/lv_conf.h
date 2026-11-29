/*
 * LVGL v9 Konfiguration für das Waveshare ESP32-S3-Touch-LCD-4.3.
 * Nur die abweichenden Werte — alles andere bekommt LVGL-Defaults
 * (siehe lv_conf_template.h der installierten LVGL-Version).
 *
 * Aktivierung: Build-Flag -DLV_CONF_INCLUDE_SIMPLE (siehe platformio.ini),
 * diese Datei liegt im Include-Pfad (include/).
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>
/* Der von EEZ Studio generierte Code (src/eez_ui/ui.c) nutzt strcmp, ohne selbst
 * <string.h> einzubinden (Template-Luecke, GCC 14: implizite Deklaration = Fehler).
 * Ueber lv_conf.h (kommt vor jedem lvgl.h-include) string.h mitliefern. */
#include <string.h>

/*====================
   COLOR SETTINGS
 *====================*/
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565  // passend zum 16-Bit-RGB-Interface (kein Byte-Swap)

/*=========================
   MEMORY SETTINGS
 *=========================*/
// C-stdlib malloc verwenden — landet dank CONFIG_SPIRAM_USE_MALLOC im PSRAM
#define LV_USE_STDLIB_MALLOC    LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING    LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF   LV_STDLIB_CLIB

/*====================
   HAL SETTINGS
 *====================*/
#define LV_DEF_REFR_PERIOD      30      // ms, Display-Refresh
#define LV_INDEV_DEF_READ_PERIOD 30     // ms, Touch-Abtastung

/*====================
   LOGGING
 *====================*/
#define LV_USE_LOG              1
#define LV_LOG_LEVEL            LV_LOG_LEVEL_WARN

/*====================
   FONTS
 *====================*/
#define LV_FONT_MONTSERRAT_14   1
#define LV_FONT_MONTSERRAT_16   1
#define LV_FONT_MONTSERRAT_28   1
#define LV_FONT_DEFAULT         &lv_font_montserrat_16

/*====================
   WIDGETS (Demo-UI)
 *====================*/
#define LV_USE_ARC              1
#define LV_USE_SLIDER           1
#define LV_USE_SWITCH           1
#define LV_USE_BUTTON           1
#define LV_USE_LABEL            1

/*====================
   OTHERS
 *====================*/
#define LV_USE_PERF_MONITOR     0
#define LV_USE_MEM_MONITOR      0

#endif /* LV_CONF_H */
