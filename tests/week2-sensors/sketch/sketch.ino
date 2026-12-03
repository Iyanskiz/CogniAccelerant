// Week 2 sensor test (runs on the STM32 chip)
// Finds the sensors on the Qwiic port, then tells Python
// every time a pad is touched or a hand swipes over the gesture sensor.

#include "Arduino_RouterBridge.h"
#include <Wire.h>
#include <Adafruit_MPR121.h>
#include <Adafruit_APDS9960.h>

const int PIEZO_PIN = 9;

Adafruit_MPR121 touch;       // the 12-key capacitive touch sensor
Adafruit_APDS9960 gesture;   // the gesture sensor
bool touchOk = false;
bool gestureOk = false;
uint16_t lastTouched = 0;    // which pads were touched last time we checked

// Python calls this: try every I2C address on the Qwiic port
// and report each one that answers
void scan_i2c() {
  for (int addr = 1; addr < 127; addr++) {
    Wire1.beginTransmission(addr);
    if (Wire1.endTransmission() == 0) {
      Bridge.notify("i2c_found", addr);
    }
  }
}

// Python calls this to play a tone on the piezo.
// The UNO Q doesn't have tone(), so we make the sound ourselves:
// flick the pin on and off really fast, freq times every second.
void beep(int freq, int ms) {
  if (freq <= 0) return;
  long halfWave = 500000L / freq;          // microseconds the pin stays on (then off)
  long waves = (long)freq * ms / 1000;     // how many on/off flicks fit in ms
  for (long i = 0; i < waves; i++) {
    digitalWrite(PIEZO_PIN, HIGH);
    delayMicroseconds(halfWave);
    digitalWrite(PIEZO_PIN, LOW);
    delayMicroseconds(halfWave);
  }
}

void setup() {
  pinMode(PIEZO_PIN, OUTPUT);
  Wire1.begin();  // Wire1 is the Qwiic port on the UNO Q

  touchOk = touch.begin(0x5A, &Wire1);
  gestureOk = gesture.begin(10, APDS9960_AGAIN_4X, 0x39, &Wire1);
  if (gestureOk) {
    gesture.enableProximity(true);
    gesture.enableGesture(true);
  }

  Bridge.begin();
  Bridge.provide_safe("scan_i2c", scan_i2c);
  Bridge.provide_safe("beep", beep);
}

void loop() {
  // Touch: report a pad the moment it gets pressed (not while it's held)
  if (touchOk) {
    uint16_t now = touch.touched();
    for (int pad = 0; pad < 12; pad++) {
      bool isOn = now & (1 << pad);
      bool wasOn = lastTouched & (1 << pad);
      if (isOn && !wasOn) {
        Bridge.notify("touched", pad);
      }
    }
    lastTouched = now;
  }

  // Gesture: report which way the hand moved
  if (gestureOk) {
    uint8_t g = gesture.readGesture();
    if (g == APDS9960_UP)    Bridge.notify("swiped", "up");
    if (g == APDS9960_DOWN)  Bridge.notify("swiped", "down");
    if (g == APDS9960_LEFT)  Bridge.notify("swiped", "left");
    if (g == APDS9960_RIGHT) Bridge.notify("swiped", "right");
  }

  delay(20);
}
