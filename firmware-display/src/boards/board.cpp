#include <Arduino.h>
#include "board.h"

void board_init() {
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  // Keep both chip-selects high before the SPI bus starts, so neither the
  // display nor the touch chip sees garbage while the other one is set up.
  pinMode(PIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(PIN_TOUCH_CS, OUTPUT);
  digitalWrite(PIN_TOUCH_CS, HIGH);

#if defined(BOARD_HELTEC_TRACKER)
  pinMode(PIN_VEXT_CTRL, OUTPUT);
  digitalWrite(PIN_VEXT_CTRL, HIGH);      // GNSS power (V1.0 boards: LOW)
#if BUILTIN_STATUS
  // Built-in 0.96" TFT on its own chip-select: deselect it until it is set up.
  pinMode(PIN_BUILTIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_CS, HIGH);
  pinMode(PIN_BUILTIN_TFT_BL, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_BL, LOW);
#else
  // The built-in 0.96" TFT shares CS/DC/CLK/MOSI with the touch screen:
  // keep it in reset so it ignores everything, and its backlight off.
  pinMode(PIN_BUILTIN_TFT_RST, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_RST, LOW);
  pinMode(PIN_BUILTIN_TFT_BL, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_BL, LOW);
#endif
  delay(20);
#endif
}
