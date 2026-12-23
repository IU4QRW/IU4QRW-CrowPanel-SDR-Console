// Tipi dell'interfaccia (in un header: il preprocessore di Arduino mette i prototipi delle
// funzioni prima del primo codice dello sketch).
#pragma once
#include <Arduino.h>
#include "src/lvgl/lvgl.h"

// Un tasto disegnato in SquareLine: oggetto, sua scritta e significato secondo la pagina
// (codice MD, AGC, indice banda...). Posizione e misure si leggono dall'oggetto.
struct Key {
  lv_obj_t **obj;
  lv_obj_t **txt;
  int16_t value;
};

// Una banda: limiti e frequenza/modo di partenza.
struct BandDef {
  const char *label;
  uint64_t lo, hi;    // Hz
  uint64_t def;       // Hz
  int8_t mode;        // codice MD
};

struct BandMem {
  uint64_t freq;
  int8_t mode;
};

enum PageId { P_VFO, P_MODE, P_FILTER, P_AUDIO, P_HF, P_VHF, P_SETTINGS, P_COUNT };
