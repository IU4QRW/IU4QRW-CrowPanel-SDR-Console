/*
  CrowPanel 1.46" (ESP32-S3) - controller per SDR Console
  ------------------------------------------------------
  Si collega via USB-C e appare come porta COM: in SDR Console
  Tools -> Options -> Controllers -> CAT (Serial Port) -> Port Selection, spuntare la porta.

  Sette pagine (swipe sinistra/destra sul display):
    1 VFO        manopola: sintonia      premi: passo         lunga: blocco sintonia
    2 Modo       manopola: evidenzia     premi: conferma      tocco: scegli
    3 Filtro     manopola: larghezza     premi: larghezza/spostamento
    4 Audio/AGC  manopola: volume        premi: mute          tocco: AGC, mute
    5 Bande HF   manopola: evidenzia     premi: conferma      tocco: scegli
    6 Bande VHF  come sopra
    7 Impostaz.  manopola: scorre/cambia premi: modifica
  Pressione lunga fuori dal VFO: torna al VFO. Dopo 30 s senza uso si torna al VFO.
  I tocchi contano al sollevamento del dito e si annullano se si preme la manopola
  (il pulsante si aziona spingendo tutto il display).

  Compilazione: Arduino ESP32 3.3.8, LovyanGFX 1.3.1
    FQBN esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,FlashMode=qio
  Programmazione: aprire la porta a 1200 baud (il pannello passa al bootloader), poi caricare
  sulla porta del bootloader.
*/

#include <Arduino.h>
#include <Preferences.h>
#include <USB.h>
#include <esp32-hal-tinyusb.h>
#include "Types.h"
#include "Hardware.h"
#include "Cat.h"

#define FIRMWARE_VERSION "1.0.5"

static Cat cat;
static Preferences prefs;

// ------------------------------------------------------------------ colori
static uint16_t C(uint32_t rgb) { return lgfx::color565(rgb >> 16, (rgb >> 8) & 0xFF, rgb & 0xFF); }
static const uint32_t COL_KEY = 0x2A2A2A, COL_GRAY = 0x9A9A9A, COL_DIM = 0x555555;
static const uint32_t COL_TEAL = 0x3DDC5A, COL_BLUE = 0x85B7EB, COL_AMBER = 0xFAC775;
static const uint32_t COL_SEL_BLUE = 0x185FA5, COL_SEL_TEAL = 0x0F6E56, COL_SEL_AMBER = 0x854F0B;
static const uint32_t COL_SEL_PURPLE = 0x534AB7, COL_RED = 0xE24B4A, COL_ORANGE = 0xEF9F27;

// ------------------------------------------------------------------ tasti delle pagine (360x360)
// Codici MD del Kenwood TS-2000. SDR Console traduce AM (5) e FM (4) secondo
// Options > Controllers > CAT > Frequency, Mode (qui: AM -> SAM, FM -> FM stretta).
// La broadcast FM non ha un codice CAT: non si puo' scegliere, e in lettura risponde MD4.
static const Btn MODE_BTNS[] = {
  {62, 84, 114, 64, "USB", 2},  {184, 84, 114, 64, "LSB", 1},
  {40, 156, 136, 64, "CW", 3},  {184, 156, 136, 64, "CW-R", 7},
  {62, 228, 114, 64, "AM", 5},  {184, 228, 114, 64, "FM", 4},
};
static const Btn FILTER_BTNS[] = {
  {42, 201, 88, 60, "", 0}, {136, 201, 88, 60, "", 1}, {229, 201, 88, 60, "", 2},
  {92, 272, 176, 40, "", 3},
};
static const Btn AUDIO_BTNS[] = {
  {39, 176, 67, 50, "Off", 0}, {109, 176, 67, 50, "Fast", 1}, {180, 176, 67, 50, "Med", 2},
  {251, 176, 71, 50, "Slow", 3}, {109, 240, 141, 53, "Mute", 4},
};
static const Btn HF_BTNS[] = {
  {58, 78, 78, 67, "160", 0}, {141, 78, 78, 67, "80", 1}, {224, 78, 78, 67, "60", 2},
  {25, 155, 71, 67, "40", 3}, {104, 155, 71, 67, "30", 4}, {184, 155, 71, 67, "20", 5}, {263, 155, 71, 67, "17", 6},
  {65, 233, 71, 67, "15", 7}, {145, 233, 71, 67, "12", 8}, {224, 233, 71, 67, "10", 9},
};
static const Btn VHF_BTNS[] = {
  {60, 78, 113, 67, "6 m", 10}, {187, 78, 113, 67, "4 m", 11},
  {42, 155, 131, 67, "2 m", 12}, {187, 155, 131, 67, "70 cm", 13},
  {67, 233, 106, 67, "23 cm", 14}, {187, 233, 106, 67, "13 cm", 15},
};
static const Btn SET_BTNS[] = {
  {56, 78, 247, 46, "Luminosita'", 0}, {56, 132, 247, 46, "Passi", 1},
  {56, 187, 247, 46, "Anello LED", 2}, {56, 242, 247, 46, "Ricevitore", 3},
};
#define COUNT(a) (int)(sizeof(a) / sizeof(a[0]))

static const BandDef BANDS[] = {
  {"160", 1810000ULL, 2000000ULL, 1840000ULL, 1},
  {"80", 3500000ULL, 3800000ULL, 3650000ULL, 1},
  {"60", 5351500ULL, 5366500ULL, 5354000ULL, 2},
  {"40", 7000000ULL, 7200000ULL, 7100000ULL, 1},
  {"30", 10100000ULL, 10150000ULL, 10120000ULL, 3},
  {"20", 14000000ULL, 14350000ULL, 14200000ULL, 2},
  {"17", 18068000ULL, 18168000ULL, 18130000ULL, 2},
  {"15", 21000000ULL, 21450000ULL, 21250000ULL, 2},
  {"12", 24890000ULL, 24990000ULL, 24940000ULL, 2},
  {"10", 28000000ULL, 29700000ULL, 28500000ULL, 2},
  {"6 m", 50000000ULL, 52000000ULL, 50150000ULL, 2},
  {"4 m", 70000000ULL, 70500000ULL, 70200000ULL, 2},
  {"2 m", 144000000ULL, 146000000ULL, 144300000ULL, 2},
  {"70 cm", 430000000ULL, 440000000ULL, 432200000ULL, 2},
  {"23 cm", 1240000000ULL, 1300000000ULL, 1296200000ULL, 2},
  {"13 cm", 2300000000ULL, 2450000000ULL, 2320200000ULL, 2},
};
static const int NBANDS = COUNT(BANDS);
static BandMem bandMem[NBANDS];
static bool bandDirty = false;
static uint32_t bandDirtyAt = 0;

// ------------------------------------------------------------------ impostazioni
// Fino a 7 passi per serie; gli 0 finali vuol dire "nessun altro passo".
// Ogni serie deve contenere DEFAULT_STEP: e' il passo all'accensione e dopo il cambio di serie.
static const uint32_t DEFAULT_STEP = 100000;   // 100 kHz
static const uint32_t STEPSETS[4][7] = {
  {1, 10, 100, 1000, 10000, 100000, 1000000},
  {10, 100, 1000, 10000, 100000, 1000000, 0},
  {1000, 10000, 100000, 1000000, 0, 0, 0},
  {100, 1000, 6250, 12500, 25000, 100000, 1000000},
};
static const char *const STEPSET_LABEL[4] = {"1 ... 1M", "10 ... 1M", "1k ... 1M", "100 ... 1M"};
static int brightness = 75;     // %
static int stepSet = 0;
static int ledMode = 1;         // 0 spento, 1 S-meter
static int stepIdx = 0;

static void loadSettings() {
  prefs.begin("ui", true);
  brightness = prefs.getInt("br", 75);
  stepSet = constrain(prefs.getInt("ss", 0), 0, 3);
  ledMode = constrain(prefs.getInt("led", 1), 0, 1);
  prefs.end();
  prefs.begin("bands", true);
  if (prefs.getBytes("m", bandMem, sizeof(bandMem)) != sizeof(bandMem)) memset(bandMem, 0, sizeof(bandMem));
  prefs.end();
}

static void saveSettings() {
  prefs.begin("ui", false);
  prefs.putInt("br", brightness);
  prefs.putInt("ss", stepSet);
  prefs.putInt("led", ledMode);
  prefs.end();
}

static void saveBands() {
  prefs.begin("bands", false);
  prefs.putBytes("m", bandMem, sizeof(bandMem));
  prefs.end();
  bandDirty = false;
}

static int stepCount() {
  int n = 0;
  while (n < 7 && STEPSETS[stepSet][n]) n++;
  return n;
}
static uint32_t currentStep() { return STEPSETS[stepSet][stepIdx % stepCount()]; }
static int defaultStepIdx() {
  for (int i = 0; i < stepCount(); i++)
    if (STEPSETS[stepSet][i] == DEFAULT_STEP) return i;
  return 0;
}

// ------------------------------------------------------------------ stato dell'interfaccia
static int page = P_VFO;
static int focus[P_COUNT] = {0};
static bool locked = false;
static bool filterShift = false;
static bool editing = false;      // impostazioni: riga in modifica
static uint32_t lastActivity = 0;
static int tapX = -1, tapY = -1;
static uint32_t tapAt = 0;

static void touchActivity() { lastActivity = millis(); }

// ------------------------------------------------------------------ utilita'
static const char *modeName(int m) {
  switch (m) {
    case 1: return "LSB"; case 2: return "USB"; case 3: return "CW";
    case 4: return "FM";  case 5: return "AM";  case 7: return "CW-R";
    case 6: case 9: return "FSK";
    default: return "---";
  }
}

// 0 SSB (e FSK), 1 CW, 2 AM, 3 FM (stretta o broadcast: per il CAT sono lo stesso modo)
static int modeClass(int m) {
  switch (m) {
    case 3: case 7: return 1;
    case 5: return 2;
    case 4: return 3;
    default: return 0;
  }
}

// Muto = volume (AG) a 0: lo stato si rilegge da SDR Console, a differenza di MU che non risponde.
static int volumeBeforeMute = 30;
static void toggleMute() {
  if (cat.r.ag < 0) return;                     // volume non ancora letto
  if (cat.r.ag > 0) { volumeBeforeMute = cat.r.ag; cat.setVolume(0); }
  else cat.setVolume(volumeBeforeMute > 0 ? volumeBeforeMute : 30);
}

// In FM (stretta e broadcast) l'AGC di SDR Console non agisce.
static bool agcUsable() { return modeClass(cat.r.mode) <= 2; }

// Per classe: SSB, CW, AM, FM. In FM l'ultimo preset (350 kHz) e' quello della broadcast FM.
static const int FILTER_PRESETS[4][3] = {
  {1800, 2700, 3000}, {250, 500, 1000}, {6000, 8000, 10000}, {12500, 25000, 350000},
};
static const char *const FILTER_LABELS[4][3] = {
  {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}, {nullptr, nullptr, "BC-FM"},
};
static const int FILTER_MIN[4] = {200, 50, 1000, 2000};
static const int FILTER_MAX[4] = {6000, 3000, 20000, 350000};

static int filterStep(int c, int w) {
  if (c <= 1) return 50;
  return w >= 30000 ? 5000 : 500;
}

static int filterWidth() {
  const RadioState &r = cat.r;
  if (r.sl < 0 && r.sh < 0) return -1;
  const int c = modeClass(r.mode);
  if (c <= 1) return abs(r.sh - r.sl);
  return 2 * abs(r.sh);
}

static void applyWidth(int w) {
  RadioState &r = cat.r;
  const int c = modeClass(r.mode);
  w = constrain(w, FILTER_MIN[c], FILTER_MAX[c]);
  int lo = max(r.sl, 0), hi;
  if (c == 0) {
    hi = lo + w;
  } else if (c == 1) {
    int mid = (r.sl + r.sh) / 2;
    if (mid < w / 2) mid = w / 2;
    lo = mid - w / 2; hi = mid + w / 2;
  } else {
    hi = w / 2;
  }
  cat.setFilter(lo, hi);
}

static void shiftFilter(int d) {
  RadioState &r = cat.r;
  int lo = r.sl + d, hi = r.sh + d;
  if (lo < 0) { hi -= lo; lo = 0; }
  cat.setFilter(lo, hi);
}

static String fmtFreq(uint64_t f) {
  char b[24];
  snprintf(b, sizeof(b), "%llu", (unsigned long long)f);
  String s(b), o;
  int n = s.length();
  for (int i = 0; i < n; i++) {
    o += s[i];
    if ((n - 1 - i) % 3 == 0 && i != n - 1) o += '.';
  }
  return o;
}

static String fmtHz(int hz) {       // 2700 -> "2,7 kHz", 500 -> "500 Hz", 6250 -> "6,25 kHz"
  if (hz < 1000) return String(hz) + " Hz";
  if (hz >= 1000000 && hz % 1000000 == 0) return String(hz / 1000000) + " MHz";
  String s = String(hz / 1000);
  int rest = hz % 1000;
  if (rest) {
    char b[8];
    snprintf(b, sizeof(b), "%03d", rest);
    String d(b);
    while (d.endsWith("0")) d.remove(d.length() - 1);
    s += "," + d;
  }
  return s + " kHz";
}

static int bandOf(uint64_t f) {
  for (int i = 0; i < NBANDS; i++) if (f >= BANDS[i].lo && f <= BANDS[i].hi) return i;
  return -1;
}

static void selectBand(int i) {
  const BandMem &m = bandMem[i];
  const bool valid = m.freq >= BANDS[i].lo && m.freq <= BANDS[i].hi;
  cat.setFreq(valid ? m.freq : BANDS[i].def);
  const bool modeOk = m.mode >= 1 && m.mode <= 7 && m.mode != 6;   // codici TS-2000 usati dal pannello
  const int md = valid && modeOk ? m.mode : BANDS[i].mode;
  if (md != cat.r.mode) cat.setMode(md);
}

static void tune(int32_t steps) {
  if (cat.r.freq == 0 || steps == 0) return;
  const int64_t st = currentStep();
  int64_t f = (int64_t)cat.r.freq;
  const int64_t base = f - f % st;
  if (steps > 0) f = base + steps * st;
  else f = (f % st) ? base + (steps + 1) * st : base + steps * st;
  if (f < 0) f = 0;
  cat.setFreq((uint64_t)f);
}

// ------------------------------------------------------------------ azioni
static const Btn *pageButtons(int p, int &n) {
  switch (p) {
    case P_MODE: n = COUNT(MODE_BTNS); return MODE_BTNS;
    case P_FILTER: n = COUNT(FILTER_BTNS); return FILTER_BTNS;
    case P_AUDIO: n = COUNT(AUDIO_BTNS); return AUDIO_BTNS;
    case P_HF: n = COUNT(HF_BTNS); return HF_BTNS;
    case P_VHF: n = COUNT(VHF_BTNS); return VHF_BTNS;
    case P_SETTINGS: n = COUNT(SET_BTNS); return SET_BTNS;
    default: n = 0; return nullptr;
  }
}

static void activate(int p, const Btn &b) {
  switch (p) {
    case P_MODE: cat.setMode(b.value); break;
    case P_FILTER:
      if (b.value < 3) applyWidth(FILTER_PRESETS[modeClass(cat.r.mode)][b.value]);
      else filterShift = !filterShift && modeClass(cat.r.mode) <= 1;
      break;
    case P_AUDIO:
      if (b.value < 4) { if (agcUsable()) cat.setAgc(b.value); }
      else toggleMute();
      break;
    case P_HF: case P_VHF: selectBand(b.value); break;
    case P_SETTINGS:
      if (b.value == 3) break;            // ricevitore: per ora solo RX1
      editing = !editing;
      if (!editing) saveSettings();
      break;
  }
}

static void changePage(int d) {
  if (editing) { editing = false; saveSettings(); }
  page = (page + d + P_COUNT) % P_COUNT;
}

static void onKnob(int32_t s) {
  if (s == 0) return;
  touchActivity();
  int n;
  const Btn *btns = pageButtons(page, n);
  switch (page) {
    case P_VFO: if (!locked) tune(s); break;
    case P_FILTER: {
      if (filterWidth() < 0) break;
      const int c = modeClass(cat.r.mode);
      if (filterShift && c <= 1) shiftFilter(s * 50);
      else {
        const int w = filterWidth(), st = filterStep(c, s > 0 ? w : w - 1);
        applyWidth((w / st + s) * st);   // si aggancia ai multipli del passo
      }
      break;
    }
    case P_AUDIO: cat.setVolume(max(cat.r.ag, 0) + s * 2); break;
    case P_SETTINGS:
      if (editing) {
        switch (focus[page]) {
          case 0: brightness = constrain(brightness + s * 5, 10, 100); setBacklight(brightness); break;
          case 1: stepSet = ((stepSet + s) % 4 + 4) % 4; stepIdx = defaultStepIdx(); break;
          case 2: ledMode = ((ledMode + s) % 2 + 2) % 2; break;
        }
        break;
      }
      // fall through: senza modifica la manopola scorre le righe
    default:
      if (n) focus[page] = ((focus[page] + s) % n + n) % n;
      break;
  }
}

static void onShortPress() {
  touchActivity();
  int n;
  const Btn *btns = pageButtons(page, n);
  switch (page) {
    case P_VFO: stepIdx = (stepIdx + 1) % stepCount(); break;
    case P_FILTER: if (modeClass(cat.r.mode) <= 1) filterShift = !filterShift; break;
    case P_AUDIO: toggleMute(); break;
    default: if (n) activate(page, btns[focus[page]]); break;
  }
}

static void onLongPress() {
  touchActivity();
  if (page == P_VFO) locked = !locked;
  else { if (editing) { editing = false; saveSettings(); } page = P_VFO; }
}

static void onTap(int x, int y) {
  touchActivity();
  tapX = x; tapY = y; tapAt = millis();
  int n;
  const Btn *btns = pageButtons(page, n);
  for (int i = 0; i < n; i++) {
    const Btn &b = btns[i];
    if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
      focus[page] = i;
      activate(page, b);
      return;
    }
  }
}

// ------------------------------------------------------------------ disegno
static void text(const String &s, int x, int y, const lgfx::IFont *f, uint32_t col, textdatum_t d = middle_center) {
  canvas.setFont(f);
  canvas.setTextDatum(d);
  canvas.setTextColor(C(col));
  canvas.drawString(s, x, y);
}

static void drawButton(const Btn &b, const String &label, bool selected, bool focused, uint32_t selCol,
                       const lgfx::IFont *f = &fonts::FreeSansBold12pt7b) {
  canvas.fillRoundRect(b.x, b.y, b.w, b.h, 14, C(selected ? selCol : COL_KEY));
  if (focused) for (int i = 0; i < 3; i++) canvas.drawRoundRect(b.x - i, b.y - i, b.w + 2 * i, b.h + 2 * i, 14 + i, TFT_WHITE);
  text(label, b.x + b.w / 2, b.y + b.h / 2 + 1, f, 0xFFFFFF);
}

static void drawTitle(const char *t) {
  text(t, 180, 44, &fonts::FreeSans12pt7b, COL_GRAY);
  if (!cat.r.link()) text("CAT --", 180, 18, &fonts::FreeSansBold9pt7b, COL_RED);
}

static void drawDots() {
  const int x0 = 180 - (P_COUNT - 1) * 7;
  for (int i = 0; i < P_COUNT; i++) canvas.fillCircle(x0 + i * 14, 340, 4, C(i == page ? 0xFFFFFF : COL_DIM));
}

static void drawEdgeArc(float frac, uint32_t col) {
  canvas.fillArc(180, 180, 176, 165, 135, 405, C(COL_KEY));
  if (frac > 0) canvas.fillArc(180, 180, 176, 165, 135, 135 + 270 * constrain(frac, 0.0f, 1.0f), C(col));
}

static String sText(int sm) {      // S-meter grezzo in passi da 3 dB (taratura da verificare)
  if (sm < 0) return "S -";
  const int db = sm * 3;
  if (db <= 54) return "S" + String(db / 6);
  return "S9+" + String(db - 54);
}

static void drawVfo() {
  const RadioState &r = cat.r;
  const bool link = r.link();
  drawEdgeArc(r.sm > 0 ? r.sm / 30.0f : 0, COL_TEAL);
  text(link ? "RX1   CAT ok" : "RX1   CAT --", 180, 62, &fonts::FreeSans9pt7b, link ? COL_TEAL : COL_RED);
  String f = r.freq ? fmtFreq(r.freq) : String("---");
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  const lgfx::IFont *ff = canvas.textWidth(f) > 300 ? (const lgfx::IFont *)&fonts::FreeSansBold18pt7b
                                                     : (const lgfx::IFont *)&fonts::FreeSansBold24pt7b;
  text(f, 180, 124, ff, 0xFFFFFF);
  const int w = filterWidth();
  text(String(modeName(r.mode)) + (w > 0 ? "   " + fmtHz(w) : ""), 180, 184, &fonts::FreeSansBold18pt7b, COL_BLUE);
  text("passo " + fmtHz(currentStep()), 180, 232, &fonts::FreeSans12pt7b, COL_AMBER);
  if (locked) text("BLOCCATO", 180, 270, &fonts::FreeSansBold12pt7b, COL_RED);
  else text(sText(r.sm), 180, 270, &fonts::FreeSans12pt7b, COL_GRAY);
}

static void drawMode() {
  drawTitle("Modo");
  for (int i = 0; i < COUNT(MODE_BTNS); i++) {
    const Btn &b = MODE_BTNS[i];
    drawButton(b, b.label, cat.r.mode == b.value, focus[P_MODE] == i, COL_SEL_BLUE);
  }
}

static void drawFilter() {
  const RadioState &r = cat.r;
  const int c = modeClass(r.mode);
  drawTitle((String("Filtro ") + modeName(r.mode)).c_str());
  const int w = filterWidth();
  text(w > 0 ? fmtHz(w) : String("---"), 180, 96, &fonts::FreeSansBold24pt7b, 0xFFFFFF);
  // barra: bordi del filtro su una scala 0..max (SSB/CW) oppure simmetrica (AM/FM)
  const int bx = 70, bw = 220, by = 134, bh = 24;
  canvas.fillRoundRect(bx, by, bw, bh, 6, C(COL_KEY));
  if (w > 0) {
    const float mx = FILTER_MAX[c];
    int x0, x1;
    if (c <= 1) { x0 = bx + bw * constrain(r.sl / mx, 0.0f, 1.0f); x1 = bx + bw * constrain(r.sh / mx, 0.0f, 1.0f); }
    else { const int half = bw / 2 * constrain(w / mx, 0.0f, 1.0f); x0 = bx + bw / 2 - half; x1 = bx + bw / 2 + half; }
    canvas.fillRoundRect(x0, by, max(x1 - x0, 6), bh, 6, C(0x1D9E75));
  }
  if (c <= 1 && r.sl >= 0) text(String(r.sl) + " - " + String(r.sh) + " Hz", 180, 178, &fonts::FreeSans9pt7b, COL_GRAY);
  for (int i = 0; i < 3; i++) {
    const int pv = FILTER_PRESETS[c][i];
    const char *lbl = FILTER_LABELS[c][i];
    String t;
    if (lbl) t = lbl;
    else if (pv < 1000) t = String(pv);
    else { t = fmtHz(pv); t.replace(" kHz", "k"); }   // "2,7k", "12,5k"
    drawButton(FILTER_BTNS[i], t, w == pv, false, COL_SEL_TEAL);
  }
  const char *lbl = c <= 1 ? (filterShift ? "manopola: sposta" : "manopola: larghezza") : "manopola: larghezza";
  drawButton(FILTER_BTNS[3], lbl, filterShift && c <= 1, false, COL_SEL_TEAL, &fonts::FreeSans9pt7b);
}

static void drawAudio() {
  const RadioState &r = cat.r;
  drawEdgeArc(r.ag > 0 ? r.ag / 100.0f : 0, COL_ORANGE);
  text("Volume", 180, 56, &fonts::FreeSans12pt7b, COL_GRAY);
  text(r.ag >= 0 ? String(r.ag) : String("--"), 180, 104, &fonts::FreeSansBold24pt7b, 0xFFFFFF);
  const bool agc = agcUsable();
  text(agc ? "AGC" : "AGC non usato in FM", 180, 158, &fonts::FreeSans9pt7b, COL_GRAY);
  for (int i = 0; i < 4; i++) {
    const Btn &b = AUDIO_BTNS[i];
    if (agc) {
      drawButton(b, b.label, r.gt == b.value, false, COL_SEL_AMBER, &fonts::FreeSansBold9pt7b);
    } else {
      canvas.fillRoundRect(b.x, b.y, b.w, b.h, 14, C(0x141414));
      text(b.label, b.x + b.w / 2, b.y + b.h / 2 + 1, &fonts::FreeSansBold9pt7b, 0x3A3A3A);
    }
  }
  const bool muted = r.ag == 0;
  drawButton(AUDIO_BTNS[4], muted ? "Muto" : "Mute", muted, false, COL_RED);
  if (!r.link()) text("CAT --", 180, 18, &fonts::FreeSansBold9pt7b, COL_RED);
}

static void drawBands(int p) {
  drawTitle(p == P_HF ? "Bande HF" : "Bande VHF/UHF");
  int n;
  const Btn *btns = pageButtons(p, n);
  const int cur = bandOf(cat.r.freq);
  for (int i = 0; i < n; i++) drawButton(btns[i], btns[i].label, cur == btns[i].value, focus[p] == i, COL_SEL_PURPLE);
}

static void drawSettings() {
  drawTitle("Impostazioni");
  for (int i = 0; i < COUNT(SET_BTNS); i++) {
    const Btn &b = SET_BTNS[i];
    const bool f = focus[P_SETTINGS] == i;
    canvas.fillRoundRect(b.x, b.y, b.w, b.h, 12, C(f && editing ? COL_SEL_AMBER : COL_KEY));
    if (f) for (int k = 0; k < 3; k++) canvas.drawRoundRect(b.x - k, b.y - k, b.w + 2 * k, b.h + 2 * k, 12 + k, TFT_WHITE);
    String v;
    switch (b.value) {
      case 0: v = String(brightness) + "%"; break;
      case 1: v = STEPSET_LABEL[stepSet]; break;
      case 2: v = ledMode ? "S-meter" : "spento"; break;
      default: v = "RX1"; break;
    }
    text(b.label, b.x + 14, b.y + b.h / 2, &fonts::FreeSans9pt7b, 0xFFFFFF, middle_left);
    text(v, b.x + b.w - 14, b.y + b.h / 2, &fonts::FreeSansBold9pt7b, COL_AMBER, middle_right);
  }
  text("v" FIRMWARE_VERSION, 180, 312, &fonts::Font2, COL_DIM);
}

// Schermata mostrata finche' SDR Console non risponde: niente valori vecchi spacciati per buoni.
static void drawWaiting() {
  const int a = (millis() / 4) % 360;
  canvas.fillArc(180, 180, 150, 142, 0, 360, C(COL_KEY));
  canvas.fillArc(180, 180, 150, 142, a, a + 70, C(COL_BLUE));
  text("In attesa di", 180, 136, &fonts::FreeSans12pt7b, COL_GRAY);
  text("SDR Console", 180, 172, &fonts::FreeSansBold18pt7b, 0xFFFFFF);
  if (tud_mounted()) {
    text("attivare la porta del pannello", 180, 218, &fonts::FreeSans9pt7b, COL_GRAY);
    text("in Controllers > CAT", 180, 242, &fonts::FreeSans9pt7b, COL_GRAY);
  } else {
    text("USB non collegato al PC", 180, 224, &fonts::FreeSansBold9pt7b, COL_RED);
  }
}

static void draw() {
  canvas.fillScreen(TFT_BLACK);
  if (!cat.r.link()) {
    drawWaiting();
    display.startWrite();
    canvas.pushSprite(0, 0);
    display.endWrite();
    return;
  }
  switch (page) {
    case P_VFO: drawVfo(); break;
    case P_MODE: drawMode(); break;
    case P_FILTER: drawFilter(); break;
    case P_AUDIO: drawAudio(); break;
    case P_HF: case P_VHF: drawBands(page); break;
    default: drawSettings(); break;
  }
  drawDots();  if (tapX >= 0 && millis() - tapAt < 300) canvas.drawCircle(tapX, tapY, 14, TFT_WHITE);   // dove e' arrivato il tocco
  display.startWrite();
  canvas.pushSprite(0, 0);
  display.endWrite();
}

static void updateLeds() {
  uint32_t c[RGB_COUNT] = {0};
  const RadioState &r = cat.r;
  if (ledMode == 1 && r.link() && r.sm > 0) {
    const int n = constrain((int)lround(r.sm / 30.0f * RGB_COUNT), 0, RGB_COUNT);
    for (int i = 0; i < n; i++) c[i] = i < 5 ? 0x002800 : (i < 7 ? 0x281800 : 0x300000);
  }
  showLeds(c);
}

// ------------------------------------------------------------------ USB
static void onCdcLineCoding(void *, esp_event_base_t, int32_t, void *data) {
  auto *d = (arduino_usb_cdc_event_data_t *)data;
  if (d->line_coding.bit_rate == 1200) usb_persist_restart(RESTART_BOOTLOADER);   // per programmare
}

// ------------------------------------------------------------------ setup / loop
void setup() {
  Serial.setRxBufferSize(1024);
  Serial.enableReboot(false);        // i programmi CAT muovono DTR/RTS: niente riavvii da quelle linee
  Serial.onEvent(ARDUINO_USB_CDC_LINE_CODING_EVENT, onCdcLineCoding);
  Serial.begin(57600);
  Serial.setTxTimeoutMs(20);

  startHardware();
  loadSettings();
  stepIdx = defaultStepIdx();   // all'accensione: passo 100 kHz
  setBacklight(brightness);
  lastActivity = millis();
}

void loop() {
  cat.service();
  const uint32_t now = millis();
  const bool link = cat.r.link();   // senza SDR Console: schermata di attesa, comandi ignorati

  // Il pulsante si aziona spingendo tutto il display, quindi uno swipe premuto puo' farlo scattare:
  // se il dito si sposta, vince lo swipe e il pulsante viene ignorato; se il pulsante scatta
  // con il dito fermo, vince il pulsante e il tocco viene ignorato.
  const bool sw = digitalRead(PIN_BUTTON) == LOW;

  // touch: tocco breve = tasto, trascinamento orizzontale = cambio pagina
  static uint32_t lastTp = 0, tStart = 0;
  static bool down = false, pressed = false, moved = false;
  static int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  if (sw) pressed = true;
  if (now - lastTp > 20) {
    lastTp = now;
    int x, y;
    const bool t = readTouch(x, y);
    if (t && !down) {
      down = true; x0 = x1 = x; y0 = y1 = y; tStart = now; pressed = sw; moved = false;
      cat.log("T giu %d,%d sw%d pag%d", x, y, sw, page);
    } else if (t) {
      if (abs(x - x1) > 15 || abs(y - y1) > 15) cat.log("T  %d,%d", x, y);
      x1 = x; y1 = y;
      if (abs(x1 - x0) > 25 || abs(y1 - y0) > 25) moved = true;
    } else if (!t && down) {
      down = false;
      const int dx = x1 - x0, dy = y1 - y0;
      cat.log("T su %d,%d dx%d dy%d %lums prem%d", x1, y1, dx, dy, (unsigned long)(now - tStart), pressed);
      if (!link) {
        // ignorato
      } else if (abs(dx) > 60 && abs(dx) > abs(dy)) {
        touchActivity(); changePage(dx < 0 ? 1 : -1);
        cat.log("PAGINA %d (swipe)", page);
      } else if (!pressed && !moved && now - tStart < 700) onTap(x0, y0);
    }
  }

  // pulsante: breve / lungo (800 ms), annullato se nel frattempo il dito si e' spostato
  static bool swDown = false, longDone = false;
  static uint32_t swT = 0;
  if (sw && !swDown && now - swT > 30) {
    swDown = true; swT = now; longDone = false;
    if (!down) moved = false;
    cat.log("P giu tocco%d", down);
  }
  if (sw && swDown && !longDone && !moved && now - swT > 800) {
    longDone = true;
    if (link) onLongPress();
    cat.log("PAGINA %d (pressione lunga)", page);
  }
  if (!sw && swDown && now - swT > 30) {
    swDown = false;
    cat.log("P su %lums mosso%d", (unsigned long)(now - swT), moved);
    if (link && !longDone && !moved) onShortPress();
    swT = now;
  }

  const int32_t steps = takeSteps();
  if (link) onKnob(steps);

  // dopo 30 s senza uso si torna al VFO (fermo mentre si aspetta SDR Console)
  // con segno: lastActivity puo' essere qualche ms dopo "now" (letto a inizio giro)
  if (!link) lastActivity = now;
  if (page != P_VFO && !editing && (int32_t)(millis() - lastActivity) > 30000) { page = P_VFO; cat.log("PAGINA 0 (timeout)"); }

#ifdef SELFTEST
  // Prova automatica (solo per la verifica, non nel firmware normale): 15 s dopo il collegamento
  // un passo ogni 10 s, mostrato in alto sullo schermo.
  {
    static uint32_t since = 0;
    static int done = -1;
    if (link && since == 0) since = now;
    if (since && now - since > 15000) {
      const int step = (now - since - 15000) / 10000;
      if (step != done && step <= 7) {
        done = step;
        switch (step) {
          case 0: cat.setMode(7); break;                      // CW-R
          case 1: cat.setMode(5); break;                      // AM
          case 2: cat.setMode(4); break;                      // FM
          case 3: applyWidth(FILTER_PRESETS[3][0]); break;    // 12,5k
          case 4: applyWidth(FILTER_PRESETS[3][1]); break;    // 25k
          case 5: cat.setMode(2); break;                      // USB
          case 6: applyWidth(2700); break;                    // preset 2,7k
          case 7: page = P_FILTER; filterShift = false; onKnob(2); break;   // manopola: +2 scatti = 2,8k
        }
      }
    }
  }
#endif

  // memoria delle bande: ultima frequenza e modo usati in ciascuna
  if (cat.r.link() && cat.r.freq) {
    const int b = bandOf(cat.r.freq);
    if (b >= 0 && (bandMem[b].freq != cat.r.freq || bandMem[b].mode != cat.r.mode)) {
      bandMem[b].freq = cat.r.freq;
      bandMem[b].mode = (int8_t)cat.r.mode;
      if (!bandDirty) bandDirtyAt = now;
      bandDirty = true;
    }
  }
  if (bandDirty && now - bandDirtyAt > 15000) saveBands();

  static uint32_t lastDraw = 0;
  if (now - lastDraw >= 40) {
    lastDraw = now;
    draw();
    updateLeds();
  }
}
