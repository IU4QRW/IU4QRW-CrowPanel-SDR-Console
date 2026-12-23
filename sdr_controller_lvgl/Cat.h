// Motore CAT verso SDR Console (sottoinsieme Kenwood TS-2000, verificato il 15/12/2026, vedi NOTE_CAT.md).
// - Interroga a rotazione: FA, SM, MD spesso; SH, SL, AG, GT ogni tanto.
// - Le scritture vanno in una casella per tipo (vince l'ultima), cosi' girando in fretta la manopola
//   non si accumula una coda. Le scritture TS-2000 non hanno risposta.
// - Per un attimo dopo una scrittura si ignorano le letture di quel tipo (potrebbero essere vecchie).
// - Si scrive direttamente su TinyUSB: Serial.write() scarta i dati se il PC non alza DTR, e
//   SDR Console apre la porta senza DTR.
// Mai comandi di trasmissione.
#pragma once
#include <Arduino.h>
#include "tusb.h"

struct RadioState {
  uint64_t freq = 0;     // Hz, ricevitore 1
  int mode = -1;         // codice MD
  int sl = -1, sh = -1;  // bordi del filtro, Hz
  int ag = -1;           // volume 0..100
  int gt = -1;           // AGC 0 off, 1 fast, 2 med, 3 slow
  int sm = -1;           // S-meter grezzo (passi da 3 dB)
  uint32_t lastRx = 0;
  bool link() const { return lastRx != 0 && millis() - lastRx < 1500; }
};

class Cat {
 public:
  RadioState r;
  bool debug = false;   // acceso dal comando "DBG1;" (solo per prove, SDR Console non lo manda mai)

  void (*onDebug)(const String &) = nullptr;   // comandi di prova (solo con PROVA)

  void log(const char *f, ...) {
    if (!debug || !tud_ready()) return;
    char b[96];
    b[0] = '#';
    va_list a; va_start(a, f); vsnprintf(b + 1, sizeof(b) - 3, f, a); va_end(a);
    strcat(b, "\r\n");
    tud_cdc_n_write(0, b, strlen(b));
    tud_cdc_n_write_flush(0);
  }

  void setFreq(uint64_t hz) { r.freq = hz; put(W_FA, fmt("FA%011llu;", (unsigned long long)hz)); }
  void setMode(int md)      { r.mode = md; put(W_MD, fmt("MD%d;", md)); }
  void setVolume(int v)     { v = constrain(v, 0, 100); r.ag = v; put(W_AG, fmt("AG0%03d;", v)); }
  void setAgc(int g)        { g = constrain(g, 0, 3); r.gt = g; put(W_GT, fmt("GT%03d;", g)); }
  void setFilter(int lo, int hi) {
    // Di norma 5 cifre; la broadcast FM a 350 kHz ne richiede 6 (SH175000).
    lo = constrain(lo, -999999, 999999); hi = constrain(hi, -999999, 999999);
    // Se il nuovo bordo basso supera quello alto attuale, si manda prima il bordo alto.
    shFirst = (r.sh >= 0 && lo >= r.sh);
    r.sl = lo; r.sh = hi;
    put(W_SL, fmt("SL%05d;", abs(lo)));
    put(W_SH, fmt("SH%05d;", abs(hi)));
  }

  void service() {
    while (Serial.available()) {
      char c = Serial.read();
      if (c == '\r' || c == '\n') continue;
      rx += c;
      if (c == ';') { onReply(rx); rx = ""; }
      if (rx.length() > 80) rx = "";
    }
    const uint32_t now = millis();
    if (!r.link() && r.lastRx != 0) {          // collegamento perso: si dimenticano i valori
      r = RadioState();
      for (auto &p : pending) p = "";
    }
    if (waiting && now - sentAt > 300) { waiting = false; rx = ""; }   // nessuna risposta
    if (waiting) return;

    // prima le scritture in attesa
    if (now - lastWrite >= 40) {
      for (int k = 0; k < W_COUNT; k++) {
        int i = k;
        if (shFirst && k == W_SL) i = W_SH; else if (shFirst && k == W_SH) i = W_SL;
        if (pending[i].length() == 0) continue;
        send(pending[i]);
        pending[i] = "";
        wroteAt[i] = lastWrite = now;
        if (i == W_SH || i == W_SL) { if (pending[W_SH].length() == 0 && pending[W_SL].length() == 0) shFirst = false; }
        return;
      }
    }

    if (now - lastPoll < 60) return;
    lastPoll = now;
    static const char *const cycle[] = {"FA;", "SM0;", "MD;", "FA;", "SM0;", nullptr};
    static const char *const extra[] = {"SH;", "SL;", "AG0;", "GT;"};
    const char *cmd = cycle[pollIdx];
    if (cmd == nullptr) { cmd = extra[extraIdx]; extraIdx = (extraIdx + 1) % 4; }
    pollIdx = (pollIdx + 1) % 6;
    send(cmd);
    waiting = true;
    sentAt = now;
  }

 private:
  enum { W_FA, W_MD, W_SL, W_SH, W_AG, W_GT, W_MU, W_COUNT };
  String pending[W_COUNT];
  uint32_t wroteAt[W_COUNT] = {0};
  bool shFirst = false;
  String rx;
  bool waiting = false;
  uint32_t sentAt = 0, lastWrite = 0, lastPoll = 0;
  int pollIdx = 0, extraIdx = 0;

  static String fmt(const char *f, ...) {
    char b[32];
    va_list a; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a);
    return String(b);
  }

  void put(int kind, const String &cmd) { pending[kind] = cmd; }

  void send(const String &s) {
    if (!tud_ready()) return;
    tud_cdc_n_write(0, s.c_str(), s.length());
    tud_cdc_n_write_flush(0);
  }

  // Vero se la lettura di quel tipo va ignorata (scrittura recente o ancora in coda).
  bool fresh(int kind) const {
    return pending[kind].length() != 0 || (wroteAt[kind] != 0 && millis() - wroteAt[kind] < 600);
  }

  static int num(const String &s, int from) { return s.substring(from, s.length() - 1).toInt(); }

  void onReply(const String &s) {
    r.lastRx = millis();
    waiting = false;
    if (s.length() < 3 || s == "?;") return;
    if (s == "DBG1;") { debug = true; log("debug on, reset %d", (int)esp_reset_reason()); return; }
    if (s == "DBG0;") { debug = false; return; }
    if (onDebug && s.startsWith("DBG")) { onDebug(s); return; }
    if (s.startsWith("FA") && s.length() >= 14) {
      if (!fresh(W_FA)) r.freq = strtoull(s.substring(2, 13).c_str(), nullptr, 10);
    } else if (s.startsWith("MD") && s.length() >= 4) {
      if (!fresh(W_MD)) r.mode = s.charAt(2) - '0';
    } else if (s.startsWith("SM") && s.length() >= 8) {
      r.sm = s.substring(3, 7).toInt();
    } else if (s.startsWith("SH") && s.length() >= 8) {
      if (!fresh(W_SH)) r.sh = num(s, 2);
    } else if (s.startsWith("SL") && s.length() >= 8) {
      if (!fresh(W_SL)) r.sl = num(s, 2);
    } else if (s.startsWith("AG") && s.length() >= 7) {
      if (!fresh(W_AG)) r.ag = num(s, 3);
    } else if (s.startsWith("GT") && s.length() >= 6) {
      if (!fresh(W_GT)) r.gt = num(s, 2);
    }
  }
};
