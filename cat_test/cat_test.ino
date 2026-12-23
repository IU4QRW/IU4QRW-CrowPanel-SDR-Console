/*
  CrowPanel 1.46" (ESP32-S3) -> SDR Console : firmware di PROVA CAT
  ---------------------------------------------------------------
  Scopo: verificare quali comandi Kenwood TS-2000 SDR Console accetta davvero.

  - Il pannello si collega via USB-C (USB nativo ESP32-S3) e appare come porta COM.
  - In SDR Console: CAT -> porta seriale = quella COM (57600 8N1).
  - Sulla porta USB passa SOLO il CAT: niente messaggi di debug.

  Comandi:
    Manopola ...........: sintonia RX1 (scrive FA)
    Pressione breve ....: cambia passo (1 / 10 / 100 / 1k / 10k Hz)
    Pressione lunga ....: "sonda" (solo comandi di LETTURA, mai TX)
    Tocco sul display ..: schermata seguente (VFO -> sonda -> test scritture)
    Manopola in sonda ..: scorre la lista
    Pressione lunga nella schermata "Test scritture": prova AG, GT, SH, SL, MD, MU
      (legge, scrive un valore di prova, rilegge, rimette l'originale; mai TX)

  Compilazione: Arduino ESP32 3.3.8, LovyanGFX 1.3.1
    FQBN esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,FlashMode=qio
    (USB-OTG TinyUSB: il chip si resetta solo con il "tocco" a 1200 baud, non con DTR/RTS)

  Display, touch ed encoder: stessi valori collaudati nel progetto CrowPanelKnob.
*/

#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>
#include <soc/gpio_reg.h>
#include <USB.h>
#include <esp32-hal-tinyusb.h>
#include "tusb.h"
#include "EncoderDecoder.h"
#include "WriteTest.h"

// ------------------------------------------------------------------ pin
static constexpr int PIN_POWER_1     = 1;
static constexpr int PIN_POWER_2     = 2;
static constexpr int PIN_POWER_LIGHT = 40;   // attivo basso
static constexpr int PIN_BACKLIGHT   = 46;
static constexpr int PIN_ENCODER_A   = 45;
static constexpr int PIN_ENCODER_B   = 42;
static constexpr int PIN_BUTTON      = 41;
static constexpr int PIN_TOUCH_SDA   = 6;
static constexpr int PIN_TOUCH_SCL   = 7;
static constexpr int PIN_TOUCH_RESET = 13;
static constexpr uint8_t TOUCH_ADDRESS = 0x15;

// ------------------------------------------------------------------ display
// Sequenza di avvio di Elecrow per questo pannello (Panel_ST77961 di LovyanGFX lascia lo schermo scuro).
struct Panel_CrowPanel146 : public lgfx::Panel_LCD {
  Panel_CrowPanel146() {
    _cfg.panel_width = _cfg.memory_width = 360;
    _cfg.panel_height = _cfg.memory_height = 360;
    _cfg.dummy_read_pixel = 8;
  }
 protected:
  const uint8_t *getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t list0[] = {
        0xDE, 1, 0x00,
        0xDF, 2, 0x98, 0x55,
        0xB2, 1, 0x1F,
        0xB7, 4, 0x00, 0x1D, 0x00, 0x45,
        0xBB, 6, 0x1B, 0x64, 0xC4, 0x1E, 0x3E, 0xF5,
        0xBC, 4, 0x03, 0x20, 0xF3, 0xC0,
        0xC0, 2, 0x22, 0xA1,
        0xC3, 11, 0x00, 0x02, 0x2A, 0x0B, 0x08, 0x48, 0x08, 0x04, 0x62, 0x30, 0x30,
        0xC4, 11, 0x40, 0x00, 0xAD, 0x68, 0x43, 0x07, 0x04, 0x16, 0x43, 0x07, 0x04,
        0xC8, 32,
        0x3F, 0x36, 0x30, 0x2D, 0x2F, 0x31, 0x2B, 0x2A, 0x27, 0x25, 0x1F, 0x14, 0x10, 0x09, 0x04, 0x00,
        0x3F, 0x36, 0x30, 0x2D, 0x2F, 0x31, 0x2B, 0x2A, 0x27, 0x25, 0x1F, 0x14, 0x10, 0x09, 0x04, 0x00,
        0xD3, 2, 0x28, 0x13,
        0xD9, 6, 0x00, 0x00, 0xFF, 0x00, 0xF0, 0x00,
        0xDE, 1, 0x01,
        0xB7, 8, 0x13, 0xE7, 0x64, 0x39, 0x06, 0x36, 0x19, 0x1C,
        0xBE, 1, 0x00,
        0xC1, 3, 0x00, 0x4A, 0x80,
        0xC2, 4, 0x00, 0x16, 0xDA, 0xE7,
        0xC7, 8, 0x00, 0x00, 0x00, 0x38, 0x08, 0x08, 0x00, 0x01,
        0xC8, 6, 0x00, 0x00, 0x00, 0x00, 0x15, 0x3B,
        0xC9, 5, 0x00, 0x16, 0x06, 0x04, 0x0A,
        0xCA, 5, 0x08, 0x35, 0x16, 0x1F, 0x1F,
        0xCB, 5, 0x01, 0x16, 0x07, 0x05, 0x0B,
        0xCC, 5, 0x09, 0x35, 0x16, 0x1F, 0x1F,
        0xCD, 5, 0x01, 0x16, 0x09, 0x0B, 0x05,
        0xCE, 5, 0x07, 0x15, 0x1F, 0x16, 0x1F,
        0xCF, 5, 0x00, 0x16, 0x08, 0x0A, 0x04,
        0xD0, 5, 0x06, 0x15, 0x1F, 0x16, 0x1F,
        0xD1, 2, 0x02, 0x30,
        0xD2, 5, 0x02, 0x03, 0x52, 0xDF, 0xDD,
        0xD3, 3, 0x3B, 0x04, 0x48,
        0xD5, 7, 0x10, 0x10, 0x07, 0x07, 0x0F, 0x94, 0x26,
        0xD6, 3, 0x00, 0x00, 0x40,
        0xD7, 3, 0x00, 0x00, 0x20,
        0xDE, 1, 0x02,
        0xB6, 1, 0x1C,
        0xDE, 1, 0x00,
        0x4D, 1, 0x00,
        0x4E, 1, 0x00,
        0x4F, 1, 0x00,
        0x4C, 1 + CMD_INIT_DELAY, 0x01, 10,
        0x4C, 1, 0x00,
        0x35, 0,
        0x3A, 1, 0x05,
        0x2A, 4, 0x00, 0x00, 0x01, 0x67,
        0x2B, 4, 0x00, 0x00, 0x01, 0x67,
        CMD_SLPOUT, CMD_INIT_DELAY, 120,
        CMD_DISPON, 0,
        0xFF, 0xFF,
    };
    return listno == 0 ? list0 : nullptr;
  }
  void setColorDepth_impl(lgfx::color_depth_t depth) override {
    _write_depth = ((int)depth & lgfx::color_depth_t::bit_mask) > 16 ? lgfx::rgb888_3Byte : lgfx::rgb565_2Byte;
    _read_depth = _write_depth;
  }
};

class Display : public lgfx::LGFX_Device {
  Panel_CrowPanel146 panel;
  lgfx::Bus_SPI bus;
 public:
  Display() {
    auto b = bus.config();
    b.spi_host = SPI2_HOST; b.spi_mode = 0;
    b.freq_write = 80000000; b.freq_read = 20000000;
    b.spi_3wire = true; b.use_lock = true; b.dma_channel = SPI_DMA_CH_AUTO;
    b.pin_sclk = 10; b.pin_mosi = 11; b.pin_miso = -1; b.pin_dc = 3;
    bus.config(b);
    panel.setBus(&bus);
    auto p = panel.config();
    p.pin_cs = 9; p.pin_rst = 14; p.pin_busy = -1;
    p.memory_width = p.panel_width = 360;
    p.memory_height = p.panel_height = 360;
    p.invert = false; p.rgb_order = true;
    p.readable = false; p.bus_shared = false;
    panel.config(p);
    setPanel(&panel);
  }
};

static Display display;
static LGFX_Sprite fb(&display);

// ------------------------------------------------------------------ encoder (timer 0,5 ms, vedi EncoderDecoder.h)
static EncoderDecoder encoder;
static hw_timer_t *encoderTimer = nullptr;
static portMUX_TYPE encoderLock = portMUX_INITIALIZER_UNLOCKED;
static volatile int32_t encSteps = 0;

static inline bool IRAM_ATTR contact(int pin) { return (REG_READ(GPIO_IN1_REG) >> (pin - 32)) & 1; }

static void IRAM_ATTR onEncoderTimer() {
  const int step = encoder.sample(contact(PIN_ENCODER_A), contact(PIN_ENCODER_B));
  if (step == 0) return;
  portENTER_CRITICAL_ISR(&encoderLock);
  encSteps = encSteps + step;
  portEXIT_CRITICAL_ISR(&encoderLock);
}

static int32_t takeSteps() {
  portENTER_CRITICAL(&encoderLock);
  int32_t s = encSteps; encSteps = 0;
  portEXIT_CRITICAL(&encoderLock);
  return s;
}

static void startEncoder() {
  pinMode(PIN_ENCODER_A, INPUT);   // resistori di richiamo sulla scheda
  pinMode(PIN_ENCODER_B, INPUT);
  delay(5);
  encoder.pairs = false;           // sul 1.46" uno scatto = un cambio di A = un passo
  encoder.begin(contact(PIN_ENCODER_A), contact(PIN_ENCODER_B));
  encoderTimer = timerBegin(1000000);
  timerAttachInterrupt(encoderTimer, &onEncoderTimer);
  timerAlarm(encoderTimer, 500, true, 0);
}

// ------------------------------------------------------------------ touch (CST816D)
static void startTouch() {
  Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, 400000);
  Wire.setTimeOut(10);
  pinMode(PIN_TOUCH_RESET, OUTPUT);
  digitalWrite(PIN_TOUCH_RESET, LOW);  delay(10);
  digitalWrite(PIN_TOUCH_RESET, HIGH); delay(60);
  Wire.beginTransmission(TOUCH_ADDRESS); Wire.write(0xFE); Wire.write(0x01); Wire.endTransmission();
}

static bool touchFinger() {
  Wire.beginTransmission(TOUCH_ADDRESS);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(TOUCH_ADDRESS, (uint8_t)5) != 5) return false;
  uint8_t d[5];
  for (uint8_t &v : d) v = Wire.read();
  const uint8_t n = d[0] & 0x0F;
  return n > 0 && n < 3;
}

// ------------------------------------------------------------------ stato radio
static uint64_t freqHz    = 0;
static int      modeCode  = -1;
static int      smeter    = -1;
static uint32_t lastRx    = 0;      // ultimo messaggio CAT ricevuto
static uint32_t lastWrite = 0;      // ultima scrittura FA (per ignorare i poll vecchi)
static int      nErrors   = 0;      // risposte "?;"
static String   lastRaw;

static const uint32_t steps[] = {1, 10, 100, 1000, 10000};
static int stepIdx = 2;

static const char *modeName(int m) {
  switch (m) {
    case 0: return "DSB";  case 1: return "LSB"; case 2: return "USB";
    case 3: return "CW-U"; case 4: return "FM";  case 5: return "SAM";
    case 7: return "CW-L"; case 8: return "WFM"; case 9: return "BFM";
    default: return "---";
  }
}

// ------------------------------------------------------------------ sonda (solo letture)
struct Probe { const char *cmd; String reply; };
static Probe probes[] = {
  {"FA;",""},{"FB;",""},{"FC;",""},{"IF;",""},{"MD;",""},{"SM0;",""},
  {"AG0;",""},{"GT;",""},{"SH;",""},{"SL;",""},{"MU;",""},{"AI;",""},
  {"PS;",""},{"NA;",""},{"SA;",""},{"FR;",""},{"FT;",""},
  {"RG0;",""},{"SQ0;",""},{"RT;",""},{"XT;",""},{"RA0;",""},{"PA0;",""},
  {"NB;",""},{"NR;",""},{"BC;",""},{"ID;",""},{"FW;",""},{"VX;",""}
};
static const int NPROBES = sizeof(probes) / sizeof(probes[0]);
static int  probeIdx = -1;          // -1 = sonda ferma
static int  probeScroll = 0;

enum ScreenId { SCR_VFO, SCR_PROBE, SCR_WRITE, SCR_COUNT };
static int screen = SCR_VFO;

// ------------------------------------------------------------------ test delle scritture
// Per ogni comando: legge il valore originale, scrive un valore di prova, rilegge,
// rimette l'originale e rilegge. Mai TX.
static WTest wtests[] = {
  {"AG", "AG0;"}, {"GT", "GT;"}, {"SH", "SH;"}, {"SL", "SL;"}, {"MD", "MD;"}, {"MU", "MU;"},
};
static const int NWTESTS = sizeof(wtests) / sizeof(wtests[0]);
static int wIdx = -1;               // -1 = test fermo
static int wStage = 0;              // 0 leggi, 1 scrivi prova, 2 rileggi, 3 rimetti, 4 rileggi

static int numAfter(const String &s, int from) {   // numero da 'from' fino al ';'
  return s.substring(from, s.length() - 1).toInt();
}

static String makeTestCmd(const WTest &t) {
  char b[24];
  const String &o = t.orig;
  if (!strcmp(t.name, "AG")) {
    int v = o.length() >= 7 ? numAfter(o, 3) : 50;
    snprintf(b, sizeof(b), "AG0%03d;", v >= 50 ? v - 10 : v + 10);
  } else if (!strcmp(t.name, "GT")) {
    snprintf(b, sizeof(b), "GT00%d;", (o.length() >= 6 && o.charAt(4) == '3') ? 1 : 3);
  } else if (!strcmp(t.name, "SH")) {
    int v = o.length() >= 8 ? numAfter(o, 2) : 0;
    snprintf(b, sizeof(b), "SH%05d;", v == 3000 ? 2500 : 3000);
  } else if (!strcmp(t.name, "SL")) {
    int v = o.length() >= 8 ? numAfter(o, 2) : 0;
    snprintf(b, sizeof(b), "SL%05d;", v == 300 ? 200 : 300);
  } else if (!strcmp(t.name, "MD")) {
    snprintf(b, sizeof(b), "MD%d;", o == "MD1;" ? 2 : 1);
  } else {                           // MU: mute per un attimo
    strcpy(b, "MU1;");
  }
  return String(b);
}

static String restoreCmd(const WTest &t) {
  if (!strcmp(t.name, "MU")) return t.orig.length() ? t.orig : String("MU0;");
  return t.orig;
}

static const char *wVerdict(const WTest &t) {
  if (t.wReply == "?;") return "RIFIUTATO";
  if (t.back.length() == 0) return "nessuna lettura";
  if (t.back == t.testCmd) return "OK";
  if (t.back == t.orig) return "ignorato";
  return "diverso";
}

// Prossimo comando del test (stringa vuota = nessuno). Il risultato del passo arriva in wStep().
static String wCommand() {
  WTest &t = wtests[wIdx];
  switch (wStage) {
    case 0: return t.readCmd;
    case 1: t.testCmd = makeTestCmd(t); return t.testCmd;
    case 2: return t.readCmd;
    case 3: return restoreCmd(t);
    default: return t.readCmd;
  }
}

static void wStep(const String &r) {   // r = risposta, "" se non e' arrivata
  WTest &t = wtests[wIdx];
  switch (wStage) {
    case 0: t.orig = r; break;
    case 1: t.wReply = r; break;
    case 2: t.back = r; break;
    case 3: break;
    default: t.restored = r; break;
  }
  if (++wStage > 4) { wStage = 0; if (++wIdx >= NWTESTS) wIdx = -1; }
}

// ------------------------------------------------------------------ CAT
static String rxBuf;
static bool   waiting = false;
static uint32_t sentAt = 0;
static int    pollIdx = 0;
static int32_t pendingTune = 0;

// Scrittura diretta su TinyUSB: Serial.write() del core scarta i dati se il PC non alza DTR,
// e SDR Console apre la porta senza DTR.
static void catWrite(const char *s) {
  if (!tud_ready()) return;
  tud_cdc_n_write(0, s, strlen(s));
  tud_cdc_n_write_flush(0);
}

static void catSend(const char *s) {
  catWrite(s);
  waiting = true;
  sentAt = millis();
}

static void probeNext(const String &r) {
  probes[probeIdx].reply = r;
  if (++probeIdx >= NPROBES) probeIdx = -1;
}

static void handleReply(const String &r) {
  lastRx = millis();
  lastRaw = r;
  if (r == "?;") nErrors++;
  waiting = false;
  if (probeIdx >= 0) { probeNext(r); return; }
  if (wIdx >= 0) { wStep(r); return; }

  if (r.startsWith("FA") && r.length() >= 14) {
    if (millis() - lastWrite > 400) freqHz = strtoull(r.substring(2, 13).c_str(), nullptr, 10);
  } else if (r.startsWith("MD") && r.length() >= 4) {
    modeCode = r.charAt(2) - '0';
  } else if (r.startsWith("SM") && r.length() >= 7) {
    smeter = r.substring(r.length() - 5, r.length() - 1).toInt();
  }
}

static void catService() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') continue;
    rxBuf += c;
    if (c == ';') { handleReply(rxBuf); rxBuf = ""; }
    if (rxBuf.length() > 80) rxBuf = "";
  }
  if (waiting && millis() - sentAt > 300) {       // nessuna risposta
    waiting = false;
    rxBuf = "";
    if (probeIdx >= 0) probeNext("(nessuna risposta)");
    else if (wIdx >= 0) wStep("");
  }
  if (waiting) return;

  if (probeIdx >= 0) { catSend(probes[probeIdx].cmd); return; }
  if (wIdx >= 0) {
    static uint32_t lastW = 0;
    if (millis() - lastW < 150) return;            // un attimo fra un passo e l'altro
    lastW = millis();
    String c = wCommand();
    catSend(c.c_str());
    return;
  }

  // sintonia: FA in scrittura non ha risposta nel TS-2000
  if (screen == SCR_VFO) pendingTune += takeSteps();
  if (freqHz == 0) pendingTune = 0;                // frequenza ignota: non scriviamo
  static uint32_t lastTune = 0;
  if (pendingTune != 0 && millis() - lastTune > 40) {
    int64_t f = (int64_t)freqHz + (int64_t)pendingTune * steps[stepIdx];
    if (f < 0) f = 0;
    freqHz = (uint64_t)f;
    pendingTune = 0;
    char cmd[20];
    snprintf(cmd, sizeof(cmd), "FA%011llu;", (unsigned long long)freqHz);
    catWrite(cmd);
    lastWrite = lastTune = millis();
    return;
  }

  static uint32_t lastPoll = 0;
  if (millis() - lastPoll < 100) return;
  lastPoll = millis();
  static const char *polls[] = {"FA;", "MD;", "SM0;"};
  catSend(polls[pollIdx]);
  pollIdx = (pollIdx + 1) % 3;
}

// ------------------------------------------------------------------ disegno
static void fmtFreq(char *out, uint64_t f) {
  sprintf(out, "%lu.%03lu.%03lu", (unsigned long)(f / 1000000ULL),
          (unsigned long)((f / 1000) % 1000), (unsigned long)(f % 1000));
}

static void drawVfo() {
  fb.fillScreen(TFT_BLACK);
  const bool link = lastRx && (millis() - lastRx) < 1500;

  // S-meter ad arco sul bordo (valore grezzo, fondo scala 30 da verificare)
  fb.fillArc(180, 180, 176, 166, 135, 405, 0x2104);
  if (smeter > 0) {
    float frac = constrain(smeter / 30.0f, 0.0f, 1.0f);
    fb.fillArc(180, 180, 176, 166, 135, 135 + 270 * frac, TFT_GREEN);
  }

  char buf[40];
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(link ? TFT_GREEN : TFT_RED);
  fb.drawString(link ? "CAT OK" : "CAT --", 180, 60);

  fb.setTextColor(TFT_WHITE);
  fb.setFont(&fonts::FreeSansBold24pt7b);
  if (freqHz) fmtFreq(buf, freqHz); else strcpy(buf, "---");
  fb.drawString(buf, 180, 160);

  fb.setFont(&fonts::FreeSansBold18pt7b);
  fb.setTextColor(TFT_CYAN);
  fb.drawString(modeName(modeCode), 180, 220);

  fb.setFont(&fonts::FreeSans12pt7b);
  fb.setTextColor(TFT_YELLOW);
  const uint32_t s = steps[stepIdx];
  if (s >= 1000) sprintf(buf, "Passo %lu kHz", (unsigned long)(s / 1000));
  else           sprintf(buf, "Passo %lu Hz", (unsigned long)s);
  fb.drawString(buf, 180, 262);

  fb.setFont(&fonts::Font2);
  fb.setTextColor(TFT_DARKGREY);
  sprintf(buf, "S=%d  err=%d", smeter, nErrors);
  fb.drawString(buf, 180, 296);
  fb.drawString(lastRaw, 180, 314);
}

static void drawProbe() {
  fb.fillScreen(TFT_BLACK);
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(TFT_YELLOW);
  fb.drawString(probeIdx >= 0 ? "Sonda in corso..." : "Risultati sonda", 180, 40);

  fb.setFont(&fonts::Font2);
  fb.setTextDatum(middle_left);
  const int rows = 12;
  probeScroll = constrain(probeScroll, 0, max(0, NPROBES - rows));
  for (int i = 0; i < rows && i + probeScroll < NPROBES; i++) {
    const Probe &p = probes[i + probeScroll];
    const int y = 72 + i * 19;
    fb.setTextColor(TFT_CYAN);
    fb.drawString(p.cmd, 48, y);
    uint16_t col = p.reply.length() == 0    ? TFT_DARKGREY
                 : p.reply == "?;"          ? TFT_RED
                 : p.reply.startsWith("(")  ? TFT_ORANGE : TFT_GREEN;
    fb.setTextColor(col);
    String r = p.reply.length() ? p.reply : String("-");
    if (r.length() > 26) r = r.substring(0, 26) + "..";
    fb.drawString(r, 100, y);
  }
  fb.setTextDatum(middle_center);
  fb.setTextColor(TFT_DARKGREY);
  fb.drawString("tocca: schermata seguente", 180, 318);
}

static String valOf(const String &s) {          // "AG0026;" -> "0026"
  return s.length() >= 3 ? s.substring(2, s.length() - 1) : String("-");
}

static void drawWrite() {
  fb.fillScreen(TFT_BLACK);
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(TFT_YELLOW);
  fb.drawString(wIdx >= 0 ? "Test scritture..." : "Test scritture", 180, 40);

  fb.setFont(&fonts::Font2);
  fb.setTextDatum(middle_left);
  for (int i = 0; i < NWTESTS; i++) {
    const WTest &t = wtests[i];
    const int y = 70 + i * 38;
    char b[64];
    fb.setTextColor(TFT_CYAN);
    snprintf(b, sizeof(b), "%s  %s -> %s  letto %s", t.name, valOf(t.orig).c_str(),
             valOf(t.testCmd).c_str(), valOf(t.back).c_str());
    fb.drawString(t.testCmd.length() ? b : t.name, 45, y);
    if (t.restored.length() || (wIdx > i || wIdx < 0) && t.testCmd.length()) {
      const char *v = wVerdict(t);
      fb.setTextColor(!strcmp(v, "OK") ? TFT_GREEN : !strcmp(v, "RIFIUTATO") ? TFT_RED : TFT_ORANGE);
      fb.drawString(v, 60, y + 17);
      const bool backOk = t.restored == t.orig;
      fb.setTextColor(backOk ? TFT_DARKGREY : TFT_ORANGE);
      fb.drawString(backOk ? "ripristinato" : ("ora " + valOf(t.restored)).c_str(), 190, y + 17);
    }
  }
  fb.setTextDatum(middle_center);
  fb.setTextColor(TFT_DARKGREY);
  fb.drawString(wIdx >= 0 ? "attendere" : "premi a lungo per avviare", 180, 318);
}

// ------------------------------------------------------------------ setup / loop
static void onCdcLineCoding(void *, esp_event_base_t, int32_t, void *data) {
  auto *d = (arduino_usb_cdc_event_data_t *)data;
  if (d->line_coding.bit_rate == 1200) usb_persist_restart(RESTART_BOOTLOADER);
}

void setup() {
  Serial.setRxBufferSize(1024);
  // I programmi CAT muovono DTR/RTS a piacere: il riavvio automatico da quelle linee si spegne.
  // Resta solo il "tocco" a 1200 baud (lo usa arduino-cli per programmare).
  Serial.enableReboot(false);
  Serial.onEvent(ARDUINO_USB_CDC_LINE_CODING_EVENT, onCdcLineCoding);
  Serial.begin(57600);               // USB CDC: la velocita' e' indifferente
  Serial.setTxTimeoutMs(20);         // 0 = non trasmette mai nulla in questo core

  pinMode(PIN_POWER_LIGHT, OUTPUT); digitalWrite(PIN_POWER_LIGHT, LOW);
  pinMode(PIN_POWER_1, OUTPUT);     digitalWrite(PIN_POWER_1, HIGH);
  pinMode(PIN_POWER_2, OUTPUT);     digitalWrite(PIN_POWER_2, HIGH);
  pinMode(17, OUTPUT);              digitalWrite(17, HIGH);   // come Elecrow
  delay(50);

  display.init();
  display.fillScreen(TFT_BLACK);
  fb.setColorDepth(16);
  fb.setPsram(true);
  if (fb.createSprite(360, 360) == nullptr) { fb.setPsram(false); fb.createSprite(360, 360); }
  ledcAttach(PIN_BACKLIGHT, 5000, 8);
  ledcWrite(PIN_BACKLIGHT, 190);

  startTouch();
  startEncoder();
  pinMode(PIN_BUTTON, INPUT_PULLUP);
}

void loop() {
  catService();

  // pulsante: breve = passo, lungo (>800 ms) = sonda
  static bool swDown = false, longDone = false;
  static uint32_t swT = 0;
  const bool sw = digitalRead(PIN_BUTTON) == LOW;
  if (sw && !swDown) { swDown = true; swT = millis(); longDone = false; }
  if (sw && swDown && !longDone && millis() - swT > 800) {
    longDone = true;
    if (probeIdx < 0 && wIdx < 0) {
      if (screen == SCR_WRITE) {                   // test delle scritture
        for (auto &t : wtests) { t.orig = t.testCmd = t.wReply = t.back = t.restored = ""; }
        wIdx = 0; wStage = 0;
      } else {                                     // sonda di sola lettura
        for (auto &p : probes) p.reply = "";
        probeIdx = 0; probeScroll = 0; screen = SCR_PROBE;
      }
    }
  }
  if (!sw && swDown) {
    swDown = false;
    if (!longDone && millis() - swT > 30) stepIdx = (stepIdx + 1) % 5;
  }

  if (screen == SCR_PROBE) probeScroll += takeSteps();   // in sonda la manopola scorre
  else if (screen == SCR_WRITE) takeSteps();             // qui la manopola non fa nulla

  // touch: un tocco cambia schermata. Il pulsante si preme spingendo tutto il display, e la
  // spinta viene letta anche come tocco: il cambio avviene al sollevamento del dito, solo se
  // nel frattempo il pulsante non e' stato premuto, e se il tocco e' stato breve.
  static uint32_t lastTp = 0, touchStart = 0;
  static bool wasTouched = false, touchSpoiled = false;
  if (sw) touchSpoiled = true;
  if (millis() - lastTp > 25) {
    lastTp = millis();
    const bool t = touchFinger();
    if (t && !wasTouched) { touchStart = millis(); touchSpoiled = sw; }
    if (!t && wasTouched) {
      const uint32_t held = millis() - touchStart;
      if (!touchSpoiled && held < 600) screen = (screen + 1) % SCR_COUNT;
    }
    wasTouched = t;
  }

  static uint32_t lastDraw = 0;
  if (millis() - lastDraw > 40) {
    lastDraw = millis();
    if (screen == SCR_PROBE) drawProbe();
    else if (screen == SCR_WRITE) drawWrite();
    else drawVfo();
    display.startWrite();
    fb.pushSprite(0, 0);
    display.endWrite();
  }
}
