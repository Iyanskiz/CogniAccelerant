// Week 2 sensor test (runs on the STM32 chip)
// Finds the sensors on the Qwiic port, then tells Python
// every time a pad is touched or a hand swipes over the gesture sensor.

#include "Arduino_RouterBridge.h"
#include <Wire.h>
#include <Adafruit_MPR121.h>
#include <Adafruit_APDS9960.h>

const int PIEZO_PIN = 9;

// Touch tuning: a bigger number means you have to touch more firmly.
// Raise these if pads trigger on their own, lower them if touches get missed.
const int TOUCH_LEVEL = 20;
const int RELEASE_LEVEL = 10;

const int TOUCH_GAP_MS = 150;   // ignore the same pad again this soon (stops double taps)
const int SWIPE_GAP_MS = 600;   // ignore swipes this soon after one (stops the "pull back" swipe)

Adafruit_MPR121 touch;       // the 12-key capacitive touch sensor
Adafruit_APDS9960 gesture;   // the gesture sensor
bool touchOk = false;
bool gestureOk = false;
uint16_t lastTouched = 0;          // which pads were touched last time we checked
unsigned long lastPadTime[12];     // when each pad was last reported
unsigned long lastSwipeTime = 0;   // when the last swipe was reported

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

  // Don't touch the pads while the app starts: the sensor learns
  // what "not touched" looks like right here.
  touchOk = touch.begin(0x5A, &Wire1);
  if (touchOk) {
    touch.setThresholds(TOUCH_LEVEL, RELEASE_LEVEL);
  }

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
  // Touch: report a pad the moment it gets pressed (not while it's held).
  // If a finger lands on two pads at once, only report the one
  // it's pressing hardest (the biggest change from its normal reading).
  if (touchOk) {
    uint16_t now = touch.touched();
    uint16_t justPressed = now & ~lastTouched;

    int bestPad = -1;
    int bestChange = -10000;
    for (int pad = 0; pad < 12; pad++) {
      if (justPressed & (1 << pad)) {
        int change = touch.baselineData(pad) - touch.filteredData(pad);
        if (change > bestChange) {
          bestChange = change;
          bestPad = pad;
        }
      }
    }

    if (bestPad >= 0 && millis() - lastPadTime[bestPad] > TOUCH_GAP_MS) {
      Bridge.notify("touched", bestPad);
      lastPadTime[bestPad] = millis();
    }
    lastTouched = now;
  }

  // Gesture: report which way the hand moved, then take a short break
  // so pulling your hand back doesn't count as a swipe the other way
  if (gestureOk) {
    uint8_t g = gesture.readGesture();
    if (g != 0 && millis() - lastSwipeTime > SWIPE_GAP_MS) {
      if (g == APDS9960_UP)    Bridge.notify("swiped", "up");
      if (g == APDS9960_DOWN)  Bridge.notify("swiped", "down");
      if (g == APDS9960_LEFT)  Bridge.notify("swiped", "left");
      if (g == APDS9960_RIGHT) Bridge.notify("swiped", "right");
      lastSwipeTime = millis();
    }
  }

  delay(20);
}
