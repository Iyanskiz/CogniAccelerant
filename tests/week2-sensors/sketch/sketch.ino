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

// Swipe tuning
const int HAND_START = 15;      // how close a hand has to get before the sensor starts watching (lower = farther)
const int MIN_LIGHT = 5;        // ignore readings weaker than this (lower = farther, but more noise)
const int MIN_MOVE = 30;        // how far the hand has to travel to count as a swipe
const int SWIPE_GAP_MS = 400;   // ignore swipes this soon after one

Adafruit_MPR121 touch;       // the 12-key capacitive touch sensor
Adafruit_APDS9960 gesture;   // the gesture sensor
bool touchOk = false;
bool gestureOk = false;
uint16_t lastTouched = 0;          // which pads were touched last time we checked
unsigned long lastPadTime[12];     // when each pad was last reported
unsigned long lastSwipeTime = 0;   // when the last swipe was reported

// The gesture sensor has 4 tiny light sensors: up, down, left, right.
// We remember how the light was split when the hand showed up and
// when it left. The difference tells us which way the hand moved.
bool swiping = false;
int firstUD, firstLR, lastUD, lastLR;
unsigned long lastHandTime = 0;    // last time we saw the hand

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

// Read one byte from the gesture sensor
uint8_t readGestureReg(uint8_t reg) {
  Wire1.beginTransmission(0x39);
  Wire1.write(reg);
  Wire1.endTransmission(false);
  Wire1.requestFrom(0x39, 1);
  return Wire1.available() ? Wire1.read() : 0;
}

// Tell Python which way the hand went
void sendSwipe(int moveUD, int moveLR) {
  if (abs(moveUD) < MIN_MOVE && abs(moveLR) < MIN_MOVE) return;  // too small, not a swipe
  if (millis() - lastSwipeTime < SWIPE_GAP_MS) return;           // too soon after the last one

  if (abs(moveUD) > abs(moveLR)) {
    if (moveUD > 0) Bridge.notify("swiped", "down");
    else            Bridge.notify("swiped", "up");
  } else {
    if (moveLR > 0) Bridge.notify("swiped", "right");
    else            Bridge.notify("swiped", "left");
  }
  lastSwipeTime = millis();
}

// Read every light sample the sensor has saved up,
// and decide the direction once the hand is gone
void checkGesture() {
  int samples = readGestureReg(0xAE);   // how many samples are waiting
  for (int i = 0; i < samples; i++) {
    Wire1.beginTransmission(0x39);
    Wire1.write(0xFC);                  // where the samples come out, 4 bytes each
    Wire1.endTransmission(false);
    Wire1.requestFrom(0x39, 4);
    int u = Wire1.read();
    int d = Wire1.read();
    int l = Wire1.read();
    int r = Wire1.read();

    // Only count it if the hand is close enough for all 4 to see it
    if (u > MIN_LIGHT && d > MIN_LIGHT && l > MIN_LIGHT && r > MIN_LIGHT) {
      int ud = (u - d) * 100 / (u + d);   // -100 to 100: which half sees more
      int lr = (l - r) * 100 / (l + r);
      if (!swiping) {
        firstUD = ud;
        firstLR = lr;
        swiping = true;
      }
      lastUD = ud;
      lastLR = lr;
      lastHandTime = millis();
    }
  }

  // No hand for a tenth of a second: the swipe is over
  if (swiping && millis() - lastHandTime > 100) {
    swiping = false;
    sendSwipe(lastUD - firstUD, lastLR - firstLR);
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
    // Reach farther: brightest IR light, most sensitive sensor,
    // and start watching while the hand is still far away.
    // If swipes right on top of the sensor stop working, change GGAIN_8 to GGAIN_4.
    gesture.setLED(APDS9960_LEDDRIVE_100MA, APDS9960_LEDBOOST_300PCNT);
    gesture.setGestureGain(APDS9960_GGAIN_8);
    gesture.setProxGain(APDS9960_PGAIN_8X);
    gesture.setGestureProximityThreshold(HAND_START);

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

  // Gesture: watch the whole swipe, not just one moment of it
  if (gestureOk) {
    checkGesture();
  }

  delay(10);
}
