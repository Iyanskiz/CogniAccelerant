// week 1 sketch: python tells it what to do, it just turns stuff on

#include "Arduino_RouterBridge.h"
#include <Arduino_LED_Matrix.h>

const int LED_PINS[4] = {2, 3, 4, 5};  // red, blue, yellow, green

Arduino_LED_Matrix matrix;
uint8_t frame[8 * 13];  // 8 rows x 13 columns, brightness 0-7

void set_led(int led, bool on) {
  if (led < 0 || led > 3) return;
  digitalWrite(LED_PINS[led], on ? HIGH : LOW);
}

// lights up the first "level" columns
void show_level(int level) {
  for (int row = 0; row < 8; row++) {
    for (int col = 0; col < 13; col++) {
      frame[row * 13 + col] = (col < level) ? 7 : 0;
    }
  }
  matrix.draw(frame);
}

void setup() {
  for (int i = 0; i < 4; i++) {
    pinMode(LED_PINS[i], OUTPUT);
  }

  matrix.begin();
  matrix.setGrayscaleBits(3);
  matrix.clear();

  Bridge.begin();
  Bridge.provide_safe("set_led", set_led);
  Bridge.provide_safe("show_level", show_level);
}

void loop() {
  // nothing here, everything runs when python calls it
}
