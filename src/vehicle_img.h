#pragma once
// VON tools/render_vehicle.py GENERIERT — nicht per Hand editieren.
// Halbtransparentes 3D-Modell des Citroen Jumper fuer den Tab "Lage".
#include "lvgl.h"

#define VEH_IMG_W   380
#define VEH_IMG_H   350

// Boden-Ellipsen der Rad-Marker in Bild-Pixeln: X/Y = Mittelpunkt,
// RX/RY = Radien. ui.cpp zeichnet einen Kreis mit Durchmesser 2*RX und
// staucht ihn per transform_scale_y auf RY/RX (Marker liegen HINTER dem
// Bild; Position im Tab = Bildposition + X/Y).
#define VEH_WHEEL_FL_X   49
#define VEH_WHEEL_FL_Y   214
#define VEH_WHEEL_FL_RX  51
#define VEH_WHEEL_FL_RY  23
#define VEH_WHEEL_FR_X   178
#define VEH_WHEEL_FR_Y   183
#define VEH_WHEEL_FR_RX  48
#define VEH_WHEEL_FR_RY  20
#define VEH_WHEEL_RL_X   165
#define VEH_WHEEL_RL_Y   322
#define VEH_WHEEL_RL_RX  60
#define VEH_WHEEL_RL_RY  32
#define VEH_WHEEL_RR_X   308
#define VEH_WHEEL_RR_Y   279
#define VEH_WHEEL_RR_RX  57
#define VEH_WHEEL_RR_RY  28

extern const lv_image_dsc_t vehicle_img;
