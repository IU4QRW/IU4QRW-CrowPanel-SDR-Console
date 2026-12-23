// Una riga del test delle scritture CAT (in un header: il preprocessore di Arduino
// mette i prototipi delle funzioni prima del primo codice dello sketch).
#pragma once
#include <Arduino.h>

struct WTest {
  const char *name;
  const char *readCmd;
  String orig, testCmd, wReply, back, restored;
};
