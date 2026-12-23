/*
  CrowPanel 1.46" (ESP32-S3) - controller per SDR Console, grafica SquareLine Studio
  ----------------------------------------------------------------------------------
  Stesse funzioni del firmware 1.0.5 (cartella sdr_controller), ma le pagine sono disegnate
  con SquareLine Studio 1.6.3 (progetto: squareline\CrowPanel_SDR\CrowPanel_SDR.spj).

  Per cambiare la grafica: modificare il progetto in SquareLine, poi Export > Export UI Files
  (scrive in src\ui), poi compilare e caricare questo sketch. I file in src\ui non si toccano a mano.
  Si possono spostare, ridimensionare e ricolorare gli oggetti; non vanno cambiati i loro NOMI,
  perche' il programma li cerca per nome. I tasti funzionano ovunque vengano spostati.
  Stati usati: CHECKED = tasto scelto, FOCUSED = evidenziato dalla manopola, DISABLED = spento.

  Pagine e comandi: come nel manuale (swipe per cambiare pagina).

  Compilazione: Arduino ESP32 3.3.8, LovyanGFX 1.3.1. LVGL 9.1.0 e' gia' in src\lvgl.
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
#include "src/ui/ui.h"

#define FIRMWARE_VERSION "2.0.0"
#define COUNT(a) (int)(sizeof(a) / sizeof(a[0]))

static Cat cat;
static Preferences prefs;

// ------------------------------------------------------------------ bande
// Codici MD del Kenwood TS-2000. SDR Console traduce AM (5) e FM (4) secondo
// Options > Controllers > CAT > Frequency, Mode (qui: AM -> SAM, FM -> FM stretta).
// La broadcast FM non ha un codice CAT: non si puo' scegliere, e in lettura risponde MD4.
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

// ------------------------------------------------------------------ tasti delle pagine (da SquareLine)
static const Key MODE_KEYS[] = {
  {&ui_BtnUSB, &ui_TxtUSB, 2}, {&ui_BtnLSB, &ui_TxtLSB, 1}, {&ui_BtnCW, &ui_TxtCW, 3},
  {&ui_BtnCWR, &ui_TxtCWR, 7}, {&ui_BtnAM, &ui_TxtAM, 5}, {&ui_BtnFM, &ui_TxtFM, 4},
};
static const Key FILTER_KEYS[] = {
  {&ui_BtnPreset1, &ui_TxtPreset1, 0}, {&ui_BtnPreset2, &ui_TxtPreset2, 1}, {&ui_BtnPreset3, &ui_TxtPreset3, 2},
  {&ui_BtnManopola, &ui_TxtManopola, 3},
};
static const Key AUDIO_KEYS[] = {
  {&ui_BtnAgcOff, &ui_TxtAgcOff, 0}, {&ui_BtnAgcFast, &ui_TxtAgcFast, 1}, {&ui_BtnAgcMed, &ui_TxtAgcMed, 2},
  {&ui_BtnAgcSlow, &ui_TxtAgcSlow, 3}, {&ui_BtnMute, &ui_TxtMute, 4},
};
static const Key HF_KEYS[] = {
  {&ui_BtnB160, &ui_TxtB160, 0}, {&ui_BtnB80, &ui_TxtB80, 1}, {&ui_BtnB60, &ui_TxtB60, 2}, {&ui_BtnB40, &ui_TxtB40, 3},
  {&ui_BtnB30, &ui_TxtB30, 4}, {&ui_BtnB20, &ui_TxtB20, 5}, {&ui_BtnB17, &ui_TxtB17, 6}, {&ui_BtnB15, &ui_TxtB15, 7},
  {&ui_BtnB12, &ui_TxtB12, 8}, {&ui_BtnB10, &ui_TxtB10, 9},
};
static const Key VHF_KEYS[] = {
  {&ui_BtnB6m, &ui_TxtB6m, 10}, {&ui_BtnB4m, &ui_TxtB4m, 11}, {&ui_BtnB2m, &ui_TxtB2m, 12},
  {&ui_BtnB70cm, &ui_TxtB70cm, 13}, {&ui_BtnB23cm, &ui_TxtB23cm, 14}, {&ui_BtnB13cm, &ui_TxtB13cm, 15},
};
static const Key SET_KEYS[] = {      // qui "txt" e' il valore a destra
  {&ui_RigaLumi, &ui_ValLumi, 0}, {&ui_RigaPassi, &ui_ValPassi, 1},
  {&ui_RigaLed, &ui_ValLed, 2}, {&ui_RigaRx, &ui_ValRx, 3},
};

// ------------------------------------------------------------------ azioni
static const Key *pageKeys(int p, int &n) {
  switch (p) {
    case P_MODE: n = COUNT(MODE_KEYS); return MODE_KEYS;
    case P_FILTER: n = COUNT(FILTER_KEYS); return FILTER_KEYS;
    case P_AUDIO: n = COUNT(AUDIO_KEYS); return AUDIO_KEYS;
    case P_HF: n = COUNT(HF_KEYS); return HF_KEYS;
    case P_VHF: n = COUNT(VHF_KEYS); return VHF_KEYS;
    case P_SETTINGS: n = COUNT(SET_KEYS); return SET_KEYS;
    default: n = 0; return nullptr;
  }
}

static void activate(int p, const Key &b) {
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
  const Key *btns = pageKeys(page, n);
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
  const Key *btns = pageKeys(page, n);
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

static lv_obj_t *segnoTocco = nullptr;     // cerchietto dove e' arrivato il tocco

static void onTap(int x, int y) {
  touchActivity();
  tapX = x; tapY = y; tapAt = millis();
  int n;
  const Key *btns = pageKeys(page, n);
  if (n) lv_obj_update_layout(lv_obj_get_screen(*btns[0].obj));   // posizioni valide anche appena cambiata pagina
  for (int i = 0; i < n; i++) {
    lv_area_t a;
    lv_obj_get_coords(*btns[i].obj, &a);      // dove si trova adesso il tasto disegnato in SquareLine
    if (x >= a.x1 && x <= a.x2 && y >= a.y1 && y <= a.y2) {
      focus[page] = i;
      activate(page, btns[i]);
      return;
    }
  }
}

// ------------------------------------------------------------------ LVGL
static void flushLvgl(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
  const int w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  display.startWrite();
  display.pushImage(a->x1, a->y1, w, h, (const lgfx::rgb565_t *)px);
  display.endWrite();
  lv_display_flush_ready(d);
}

static uint32_t tickLvgl() { return millis(); }

static void startLvgl() {
  lv_init();
  lv_tick_set_cb(tickLvgl);
  lv_display_t *d = lv_display_create(SCREEN, SCREEN);
  lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(d, flushLvgl);
  const size_t size = SCREEN * 60 * 2;        // 60 righe per volta, in RAM interna
  void *buf = heap_caps_aligned_alloc(16, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_display_set_buffers(d, buf, nullptr, size, LV_DISPLAY_RENDER_MODE_PARTIAL);
  ui_init();

  // il tema di LVGL ingrigisce i tasti spenti: i colori li decide gia' SquareLine
  for (int i = 0; i < 4; i++) lv_obj_set_style_color_filter_opa(*AUDIO_KEYS[i].obj, 0, LV_STATE_DISABLED);

  segnoTocco = lv_obj_create(lv_layer_top());
  lv_obj_set_size(segnoTocco, 28, 28);
  lv_obj_set_style_radius(segnoTocco, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(segnoTocco, 0, 0);
  lv_obj_set_style_border_width(segnoTocco, 1, 0);
  lv_obj_set_style_border_color(segnoTocco, lv_color_white(), 0);
  lv_obj_add_flag(segnoTocco, LV_OBJ_FLAG_HIDDEN);
}

// ------------------------------------------------------------------ aggiornamento delle pagine
// Si scrive in un oggetto solo se il valore cambia: LVGL ridisegna solo cio' che serve.
static const uint32_t COL_GRAY = 0x9A9A9A, COL_TEAL = 0x3DDC5A, COL_RED = 0xE24B4A;

static void setText(lv_obj_t *o, const String &s) {
  if (strcmp(lv_label_get_text(o), s.c_str()) != 0) lv_label_set_text(o, s.c_str());
}
static void setColor(lv_obj_t *o, uint32_t rgb) {
  const lv_color_t c = lv_color_hex(rgb);
  if (!lv_color_eq(lv_obj_get_style_text_color(o, LV_PART_MAIN), c)) lv_obj_set_style_text_color(o, c, 0);
}
static void setFont(lv_obj_t *o, const lv_font_t *f) {
  if (lv_obj_get_style_text_font(o, LV_PART_MAIN) != f) lv_obj_set_style_text_font(o, f, 0);
}
static void setKey(const Key &k, bool selected, bool focused) {
  lv_obj_set_state(*k.obj, LV_STATE_CHECKED, selected);
  lv_obj_set_state(*k.obj, LV_STATE_FOCUSED, focused);
}

static String sText(int sm) {      // S-meter grezzo in passi da 3 dB (taratura da verificare)
  if (sm < 0) return "S -";
  const int db = sm * 3;
  if (db <= 54) return "S" + String(db / 6);
  return "S9+" + String(db - 54);
}

static void updateVfo() {
  const RadioState &r = cat.r;
  lv_arc_set_value(ui_ArcSmeter, constrain(r.sm, 0, 30));
  setText(ui_TxtStato, "RX1   CAT ok");
  const String f = r.freq ? fmtFreq(r.freq) : String("---");
  setFont(ui_TxtFreq, f.length() > 11 ? &lv_font_montserrat_40 : &lv_font_montserrat_48);   // da 1 GHz in su
  setText(ui_TxtFreq, f);
  const int w = filterWidth();
  setText(ui_TxtModo, String(modeName(r.mode)) + (w > 0 ? "   " + fmtHz(w) : String("")));
  setText(ui_TxtPasso, "passo " + fmtHz(currentStep()));
  setText(ui_TxtSegnale, locked ? String("BLOCCATO") : sText(r.sm));
  setColor(ui_TxtSegnale, locked ? COL_RED : COL_GRAY);
}

static void updateMode() {
  for (int i = 0; i < COUNT(MODE_KEYS); i++) setKey(MODE_KEYS[i], cat.r.mode == MODE_KEYS[i].value, focus[P_MODE] == i);
}

static void updateFilter() {
  const RadioState &r = cat.r;
  const int c = modeClass(r.mode), w = filterWidth();
  setText(ui_TitFiltro, String("Filtro ") + modeName(r.mode));
  setText(ui_TxtLarghezza, w > 0 ? fmtHz(w) : String("---"));
  // barra: bordi del filtro su una scala 0..max (SSB/CW) oppure simmetrica (AM/FM), dentro BarraFondo
  lv_obj_update_flag(ui_BarraFiltro, LV_OBJ_FLAG_HIDDEN, w <= 0);
  if (w > 0) {
    const int bw = lv_obj_get_width(ui_BarraFondo);
    const float mx = FILTER_MAX[c];
    int x0, x1;
    if (c <= 1) { x0 = bw * constrain(r.sl / mx, 0.0f, 1.0f); x1 = bw * constrain(r.sh / mx, 0.0f, 1.0f); }
    else { const int half = bw / 2 * constrain(w / mx, 0.0f, 1.0f); x0 = bw / 2 - half; x1 = bw / 2 + half; }
    const int len = min(max(x1 - x0, 6), bw);
    x0 = min(x0, bw - len);
    lv_obj_set_width(ui_BarraFiltro, len);
    lv_obj_set_x(ui_BarraFiltro, lv_obj_get_x_aligned(ui_BarraFondo) + x0 + len / 2 - bw / 2);
  }
  setText(ui_TxtBordi, c <= 1 && r.sl >= 0 ? String(r.sl) + " - " + String(r.sh) + " Hz" : String(""));
  for (int i = 0; i < 3; i++) {
    const int pv = FILTER_PRESETS[c][i];
    const char *lbl = FILTER_LABELS[c][i];
    String t;
    if (lbl) t = lbl;
    else if (pv < 1000) t = String(pv);
    else { t = fmtHz(pv); t.replace(" kHz", "k"); }   // "2,7k", "12,5k"
    setText(*FILTER_KEYS[i].txt, t);
    setFont(*FILTER_KEYS[i].txt, t.length() > 4 ? &lv_font_montserrat_18 : &lv_font_montserrat_24);
    setKey(FILTER_KEYS[i], w == pv, false);
  }
  const bool sh = filterShift && c <= 1;
  setText(ui_TxtManopola, sh ? "manopola: sposta" : "manopola: larghezza");
  setKey(FILTER_KEYS[3], sh, false);
}

static void updateAudio() {
  const RadioState &r = cat.r;
  lv_arc_set_value(ui_ArcVolume, constrain(r.ag, 0, 100));
  setText(ui_TxtVolume, r.ag >= 0 ? String(r.ag) : String("--"));
  const bool agc = agcUsable();
  setText(ui_TxtAgc, agc ? "AGC" : "AGC non usato in FM");
  for (int i = 0; i < 4; i++) {
    const Key &k = AUDIO_KEYS[i];
    setKey(k, agc && r.gt == k.value, false);
    lv_obj_set_state(*k.obj, LV_STATE_DISABLED, !agc);
    setColor(*k.txt, agc ? 0xFFFFFF : 0x3A3A3A);
  }
  const bool muted = r.ag == 0;
  setText(ui_TxtMute, muted ? "Muto" : "Mute");
  setKey(AUDIO_KEYS[4], muted, false);
}

static void updateBands(int p) {
  int n;
  const Key *k = pageKeys(p, n);
  const int cur = bandOf(cat.r.freq);
  for (int i = 0; i < n; i++) setKey(k[i], cur == k[i].value, focus[p] == i);
}

static void updateSettings() {
  for (int i = 0; i < COUNT(SET_KEYS); i++) {
    const bool f = focus[P_SETTINGS] == i;
    setKey(SET_KEYS[i], f && editing, f);
  }
  setText(ui_ValLumi, String(brightness) + "%");
  setText(ui_ValPassi, STEPSET_LABEL[stepSet]);
  setText(ui_ValLed, ledMode ? "S-meter" : "spento");
  setText(ui_ValRx, "RX1");
  setText(ui_TxtVersione, "v" FIRMWARE_VERSION);
}

// Schermata mostrata finche' SDR Console non risponde: niente valori vecchi spacciati per buoni.
static void updateWaiting() {
  const int a = (millis() / 4) % 360;
  lv_arc_set_angles(ui_ArcAttesa, a, (a + 70) % 360);
  const bool usb = tud_mounted();
  setText(ui_TxtAttesa3, usb ? "attivare la porta del pannello\nin Controllers > CAT" : "USB non collegato al PC");
  setColor(ui_TxtAttesa3, usb ? COL_GRAY : COL_RED);
}

static void aggiornaSchermo() {
  lv_obj_t *const screens[P_COUNT] = {ui_ScrVfo, ui_ScrModo, ui_ScrFiltro, ui_ScrAudio, ui_ScrHf, ui_ScrVhf, ui_ScrImpost};
  const bool link = cat.r.link();
  if (!link) updateWaiting();
  else switch (page) {
    case P_VFO: updateVfo(); break;
    case P_MODE: updateMode(); break;
    case P_FILTER: updateFilter(); break;
    case P_AUDIO: updateAudio(); break;
    case P_HF: case P_VHF: updateBands(page); break;
    default: updateSettings(); break;
  }
  lv_obj_t *s = link ? screens[page] : ui_ScrAttesa;
  if (lv_screen_active() != s) lv_screen_load(s);

  const bool tap = link && tapX >= 0 && millis() - tapAt < 300;
  if (tap) lv_obj_set_pos(segnoTocco, tapX - 14, tapY - 14);
  lv_obj_update_flag(segnoTocco, LV_OBJ_FLAG_HIDDEN, !tap);
}

#ifdef PROVA
// Solo per il collaudo dal PC: DBGPn; pagina, DBGKn; manopola, DBGS; premuta, DBGL; lunga,
// DBGTxxxyyy; tocco, DBGF; manda la schermata (360x360 RGB565) sulla seriale.
static void comandoProva(const String &s) {
  const int v = s.substring(4, s.length() - 1).toInt();
  switch (s.charAt(3)) {
    case 'P': page = constrain(v, 0, P_COUNT - 1); touchActivity(); break;
    case 'K': onKnob(v); break;
    case 'S': onShortPress(); break;
    case 'L': onLongPress(); break;
    case 'T': onTap(v / 1000, v % 1000); break;
    case 'F': {
      aggiornaSchermo();
      for (int i = 0; i < 12; i++) { lv_timer_handler(); delay(15); }     // lascia finire le transizioni
      lv_draw_buf_t *b = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
      if (!b) { tud_cdc_n_write(0, "NOFOTO", 6); tud_cdc_n_write_flush(0); break; }
      // compressa: (ripetizioni 1..255, colore a 16 bit) in pacchetti da 63 byte
      uint8_t pk[63]; int k = 0;
      auto manda = [&]() {
        int off = 0; const uint32_t t0 = millis();
        while (off < k && millis() - t0 < 500) { off += tud_cdc_n_write(0, pk + off, k - off); tud_cdc_n_write_flush(0); delay(1); }
        k = 0;
      };
      memcpy(pk, "FOTO..", 6); k = 6;
      int run = 0; uint16_t cur = 0;
      auto scrivi = [&]() { pk[k++] = run; pk[k++] = cur & 0xFF; pk[k++] = cur >> 8; if (k == 63) manda(); };
      for (int y = 0; y < SCREEN; y++) {
        const uint16_t *p = (const uint16_t *)(b->data + y * b->header.stride);
        for (int x = 0; x < SCREEN; x++) {
          if (run && (p[x] != cur || run == 255)) { scrivi(); run = 0; }
          cur = p[x]; run++;
        }
      }
      scrivi(); if (k) manda();
      lv_draw_buf_destroy(b);
      cat.r.lastRx = millis();
      break;
    }
  }
}
#endif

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
  startLvgl();
  loadSettings();
  stepIdx = defaultStepIdx();   // all'accensione: passo 100 kHz
  setBacklight(brightness);
  lastActivity = millis();
#ifdef PROVA
  cat.onDebug = comandoProva;
#endif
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
    aggiornaSchermo();
    updateLeds();
  }
  lv_timer_handler();
}
