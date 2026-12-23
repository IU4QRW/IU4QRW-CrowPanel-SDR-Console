// Hardware del CrowPanel 1.46" (ESP32-S3): display, touch, encoder, pulsante, anello LED.
// Valori collaudati nel progetto CrowPanelKnob e nel firmware di prova cat_test.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>
#include <soc/gpio_reg.h>
#include "EncoderDecoder.h"

static constexpr int SCREEN = 360;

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
static constexpr int PIN_RGB         = 48;
static constexpr int RGB_COUNT       = 8;
static constexpr uint8_t TOUCH_ADDRESS = 0x15;

// Se il tocco risultasse ruotato o specchiato rispetto al disegno, si corregge qui.
static constexpr bool TOUCH_SWAP_XY  = false;
static constexpr bool TOUCH_MIRROR_X = false;
static constexpr bool TOUCH_MIRROR_Y = false;

// ------------------------------------------------------------------ display
// Sequenza di avvio di Elecrow (Panel_ST77961 di LovyanGFX lascia lo schermo scuro).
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
    p.memory_width = p.panel_width = SCREEN;
    p.memory_height = p.panel_height = SCREEN;
    p.invert = false; p.rgb_order = true;
    p.readable = false; p.bus_shared = false;
    panel.config(p);
    setPanel(&panel);
  }
};

static Display display;

static void setBacklight(int percent) {
  ledcWrite(PIN_BACKLIGHT, map(constrain(percent, 5, 100), 0, 100, 0, 255));
}

// ------------------------------------------------------------------ encoder (timer 0,5 ms)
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

// Vero se c'e' un dito; x e y in coordinate dello schermo (0..359).
static bool readTouch(int &x, int &y) {
  Wire.beginTransmission(TOUCH_ADDRESS);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(TOUCH_ADDRESS, (uint8_t)5) != 5) return false;
  uint8_t d[5];
  for (uint8_t &v : d) v = Wire.read();
  const uint8_t n = d[0] & 0x0F;
  if (n == 0 || n > 2) return false;
  int tx = ((d[1] & 0x0F) << 8) | d[2];
  int ty = ((d[3] & 0x0F) << 8) | d[4];
  if (TOUCH_SWAP_XY) { int t = tx; tx = ty; ty = t; }
  if (TOUCH_MIRROR_X) tx = SCREEN - 1 - tx;
  if (TOUCH_MIRROR_Y) ty = SCREEN - 1 - ty;
  x = constrain(tx, 0, SCREEN - 1);
  y = constrain(ty, 0, SCREEN - 1);
  return true;
}

// ------------------------------------------------------------------ anello LED (WS2812, GRB)
static rmt_data_t ledBits[RGB_COUNT * 24];
static uint32_t ledShown[RGB_COUNT];
static bool ledValid = false;

static void showLeds(const uint32_t rgb[RGB_COUNT]) {
  if (ledValid && memcmp(rgb, ledShown, sizeof(ledShown)) == 0) return;
  memcpy(ledShown, rgb, sizeof(ledShown));
  ledValid = true;
  int index = 0;
  for (int led = 0; led < RGB_COUNT; led++) {
    const uint8_t grb[3] = {(uint8_t)(rgb[led] >> 8), (uint8_t)(rgb[led] >> 16), (uint8_t)rgb[led]};
    for (int channel = 0; channel < 3; channel++) {
      for (int bit = 7; bit >= 0; bit--) {
        const bool one = grb[channel] & (1 << bit);
        ledBits[index].level0 = 1;
        ledBits[index].duration0 = one ? 8 : 4;   // passi di 0,1 us
        ledBits[index].level1 = 0;
        ledBits[index].duration1 = one ? 4 : 8;
        index++;
      }
    }
  }
  rmtWrite(PIN_RGB, ledBits, RGB_COUNT * 24, 10);
}

static void startHardware() {
  pinMode(PIN_POWER_LIGHT, OUTPUT); digitalWrite(PIN_POWER_LIGHT, LOW);
  pinMode(PIN_POWER_1, OUTPUT);     digitalWrite(PIN_POWER_1, HIGH);
  pinMode(PIN_POWER_2, OUTPUT);     digitalWrite(PIN_POWER_2, HIGH);
  pinMode(17, OUTPUT);              digitalWrite(17, HIGH);   // alimentazione LED, come Elecrow
  delay(50);

  rmtInit(PIN_RGB, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000);
  const uint32_t off[RGB_COUNT] = {0};
  showLeds(off);

  display.init();
  display.fillScreen(TFT_BLACK);
  ledcAttach(PIN_BACKLIGHT, 5000, 8);

  startTouch();
  startEncoder();
  pinMode(PIN_BUTTON, INPUT_PULLUP);
}
