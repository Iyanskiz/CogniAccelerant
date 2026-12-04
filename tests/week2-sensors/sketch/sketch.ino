// week 2 sketch: reads the touch + gesture sensors and tells python what happened

#include "Arduino_RouterBridge.h"
#include <Wire.h>
#include <Adafruit_MPR121.h>
#include <Adafruit_APDS9960.h>

const int PIEZO_PIN = 9;
const int LED_PINS[4] = {2, 3, 4, 5};  // red, blue, yellow, green
const int LED_ON_MS = 200;

// touch settings (higher = need to press harder)
const int TOUCH_LEVEL = 20;
const int RELEASE_LEVEL = 10;
const int TOUCH_GAP_MS = 150;   // stops one tap counting twice

// swipe settings (lower HAND_START and MIN_LIGHT = more range but more noise)
const int HAND_START = 15;
const int MIN_LIGHT = 5;
const int MAX_LIGHT = 250;      // above this it's maxed out and can't tell direction
const int MIN_MOVE = 20;        // how far your hand has to move to count
const int SWIPE_GAP_MS = 400;

Adafruit_MPR121 touch;
Adafruit_APDS9960 gesture;
bool touchOk = false;
bool gestureOk = false;
uint16_t lastTouched = 0;
unsigned long lastPadTime[12];
unsigned long lastSwipeTime = 0;

// for tracking a swipe from start to end
bool swiping = false;
int firstUD, firstLR, lastUD, lastLR;
unsigned long lastHandTime = 0;

int litLed = -1;
unsigned long ledOnTime = 0;

// up = red, right = blue, down = yellow, left = green (same for pads 0-3)
void flashLed(int led) {
  if (led < 0 || led > 3) return;
  if (litLed >= 0) digitalWrite(LED_PINS[litLed], LOW);
  digitalWrite(LED_PINS[led], HIGH);
  litLed = led;
  ledOnTime = millis();
}

// checks every address on the qwiic port and reports what answers
void scan_i2c() {
  for (int addr = 1; addr < 127; addr++) {
    Wire1.beginTransmission(addr);
    if (Wire1.endTransmission() == 0) {
      Bridge.notify("i2c_found", addr);
    }
  }
}

// uno q doesn't have tone() so i just flip the pin on and off really fast
void beep(int freq, int ms) {
  if (freq <= 0) return;
  long halfWave = 500000L / freq;
  long waves = (long)freq * ms / 1000;
  for (long i = 0; i < waves; i++) {
    digitalWrite(PIEZO_PIN, HIGH);
    delayMicroseconds(halfWave);
    digitalWrite(PIEZO_PIN, LOW);
    delayMicroseconds(halfWave);
  }
}

uint8_t readGestureReg(uint8_t reg) {
  Wire1.beginTransmission(0x39);
  Wire1.write(reg);
  Wire1.endTransmission(false);
  Wire1.requestFrom(0x39, 1);
  return Wire1.available() ? Wire1.read() : 0;
}

void sendSwipe(int moveUD, int moveLR) {
  if (abs(moveUD) < MIN_MOVE && abs(moveLR) < MIN_MOVE) return;  // too small
  if (millis() - lastSwipeTime < SWIPE_GAP_MS) return;           // too soon

  if (abs(moveUD) > abs(moveLR)) {
    if (moveUD > 0) { Bridge.notify("swiped", "down"); flashLed(2); }
    else            { Bridge.notify("swiped", "up");   flashLed(0); }
  } else {
    if (moveLR > 0) { Bridge.notify("swiped", "right"); flashLed(1); }
    else            { Bridge.notify("swiped", "left");  flashLed(3); }
  }
  lastSwipeTime = millis();
}

// the sensor has 4 little light sensors (up, down, left, right)
// i compare where the hand came in vs where it left to get the direction
void checkGesture() {
  int samples = readGestureReg(0xAE);
  for (int i = 0; i < samples; i++) {
    Wire1.beginTransmission(0x39);
    Wire1.write(0xFC);
    Wire1.endTransmission(false);
    Wire1.requestFrom(0x39, 4);
    int u = Wire1.read();
    int d = Wire1.read();
    int l = Wire1.read();
    int r = Wire1.read();

    // skip it if the hand is too far away or so close everything's maxed out
    bool farEnough = u > MIN_LIGHT && d > MIN_LIGHT && l > MIN_LIGHT && r > MIN_LIGHT;
    bool maxedOut = u >= MAX_LIGHT && d >= MAX_LIGHT && l >= MAX_LIGHT && r >= MAX_LIGHT;
    if (farEnough) {
      lastHandTime = millis();  // hand's still there even if it's maxed out
    }
    if (farEnough && !maxedOut) {
      int ud = (u - d) * 100 / (u + d);
      int lr = (l - r) * 100 / (l + r);
      if (!swiping) {
        firstUD = ud;
        firstLR = lr;
        swiping = true;
      }
      lastUD = ud;
      lastLR = lr;
    }
  }

  // hand's gone so the swipe is done
  if (swiping && millis() - lastHandTime > 100) {
    swiping = false;
    sendSwipe(lastUD - firstUD, lastLR - firstLR);
  }
}

void setup() {
  pinMode(PIEZO_PIN, OUTPUT);
  for (int i = 0; i < 4; i++) {
    pinMode(LED_PINS[i], OUTPUT);
  }
  Wire1.begin();  // Wire1 = the qwiic port

  // don't touch the pads while it starts up
  touchOk = touch.begin(0x5A, &Wire1);
  if (touchOk) {
    touch.setThresholds(TOUCH_LEVEL, RELEASE_LEVEL);
  }

  gestureOk = gesture.begin(10, APDS9960_AGAIN_4X, 0x39, &Wire1);
  if (gestureOk) {
    // max range settings. if swipes right on top stop working, change GGAIN_8 to GGAIN_4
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
  // only report a pad when it first gets pressed
  // if 2 pads get hit at once, pick the one pressed harder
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
      flashLed(bestPad);
      lastPadTime[bestPad] = millis();
    }
    lastTouched = now;
  }

  if (gestureOk) {
    checkGesture();
  }

  if (litLed >= 0 && millis() - ledOnTime > LED_ON_MS) {
    digitalWrite(LED_PINS[litLed], LOW);
    litLed = -1;
  }

  delay(10);
}
