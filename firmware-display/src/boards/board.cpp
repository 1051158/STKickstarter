#include <Arduino.h>
#include <driver/gpio.h>
#include "board.h"

void board_init() {
  // After a battery cut-off deep sleep (hal/power) some pins were held at a
  // level through the sleep: let go of them before setting them up again.
  gpio_deep_sleep_hold_dis();
#if defined(BOARD_HELTEC_TRACKER)
  for (gpio_num_t p : {(gpio_num_t)PIN_VEXT_CTRL, (gpio_num_t)PIN_TFT_BL, (gpio_num_t)PIN_BUILTIN_TFT_BL,
                       (gpio_num_t)PIN_LORA_NSS})
    gpio_hold_dis(p);
#endif

  pinMode(PIN_BUTTON, INPUT_PULLUP);

  // Keep both chip-selects high before the SPI bus starts, so neither the
  // display nor the touch chip sees garbage while the other one is set up.
  pinMode(PIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(PIN_TOUCH_CS, OUTPUT);
  digitalWrite(PIN_TOUCH_CS, HIGH);

#if defined(BOARD_HELTEC_TRACKER)
#if POWER_HAS_VBAT
  // Battery divider off until hal/power samples it (pull-down = transistor off).
  pinMode(PIN_VBAT_CTRL, INPUT_PULLDOWN);
#endif
  pinMode(PIN_VEXT_CTRL, OUTPUT);
  digitalWrite(PIN_VEXT_CTRL, HIGH);      // GNSS power (V1.0 boards: LOW)
#if BUILTIN_STATUS
  // Built-in 0.96" TFT on its own chip-select: keep it in hardware reset and
  // dark from boot (external display is primary; display.cpp only releases
  // reset if explicitly enabled via PWR BUILTIN on).
  pinMode(PIN_BUILTIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_CS, HIGH);
  pinMode(PIN_BUILTIN_TFT_RST, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_RST, LOW);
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
  delay(10);
#endif
}
