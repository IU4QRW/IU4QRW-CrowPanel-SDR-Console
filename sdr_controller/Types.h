// Tipi dell'interfaccia (in un header: il preprocessore di Arduino mette i prototipi delle
// funzioni prima del primo codice dello sketch).
#pragma once
#include <Arduino.h>

// Un tasto sullo schermo (coordinate reali 360x360).
struct Btn {
  int16_t x, y, w, h;
  const char *label;
  int16_t value;      // significato secondo la pagina (codice MD, AGC, indice banda...)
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
