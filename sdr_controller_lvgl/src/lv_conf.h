// Configurazione di LVGL 9.1.0 per il CrowPanel 1.46" (il resto resta ai valori predefiniti).
#ifndef LV_CONF_H
#define LV_CONF_H
#include <stdint.h>

#define LV_COLOR_DEPTH 16
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB
#define LV_DEF_REFR_PERIOD 30
#define LV_USE_OS LV_OS_NONE
#define LV_USE_LOG 0
#define LV_USE_THEME_DEFAULT 1
#define LV_BUILD_EXAMPLES 0
#ifdef PROVA
  #define LV_USE_SNAPSHOT 1
#endif

// Caratteri: se in SquareLine si usa un'altra misura, va accesa anche qui.
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_34 1
#define LV_FONT_MONTSERRAT_40 1
#define LV_FONT_MONTSERRAT_48 1

#endif