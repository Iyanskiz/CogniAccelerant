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
const int MIN_SAMPLES = 4;      // less than this is probably just noise
const int EDGE_SAMPLES = 3;     // averages this many readings at the start and end
const int SWIPE_GAP_MS = 400;

// if every swipe comes out turned the wrong way, try 1, 2 or 3
// (it's how many quarter turns the sensor is rotated on the board)
const int TURN = 0;

const char* DIRECTIONS[4] = {"up", "right", "down", "left"};

Adafruit_MPR121 touch;
Adafruit_APDS9960 gesture;
bool touchOk = false;
bool gestureOk = false;
uint16_t lastTouched = 0;
unsigned long lastPadTime[12];
unsigned long lastSwipeTime = 0;

// for tracking a swipe from start to end
bool swiping = false;
int sampleCount = 0;
long firstUDSum, firstLRSum;
int lastUD[EDGE_SAMPLES], lastLR[EDGE_SAMPLES];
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

void addSample(int ud, int lr) {
  if (!swiping) {
    swiping = true;
    sampleCount = 0;
    firstUDSum = 0;
    firstLRSum = 0;
  }
  if (sampleCount < EDGE_SAMPLES) {
    firstUDSum += ud;
    firstLRSum += lr;
  }
  lastUD[sampleCount % EDGE_SAMPLES] = ud;
  lastLR[sampleCount % EDGE_SAMPLES] = lr;
  sampleCount++;
}

void finishSwipe() {
  swiping = false;
  if (sampleCount < MIN_SAMPLES) return;  // too quick to be real

  // average the first few and last few readings so one bad one doesn't flip it
  int n = min(sampleCount, EDGE_SAMPLES);
  long lastUDSum = 0, lastLRSum = 0;
  for (int i = 0; i < n; i++) {
    lastUDSum += lastUD[i];
    lastLRSum += lastLR[i];
  }
  int moveUD = (lastUDSum - firstUDSum) / n;
  int moveLR = (lastLRSum - firstLRSum) / n;

  // lets python print the numbers so you can tune the settings
  Bridge.notify("swipe_info", moveUD, moveLR, sampleCount);

  if (abs(moveUD) < MIN_MOVE && abs(moveLR) < MIN_MOVE) return;  // too small
  if (millis() - lastSwipeTime < SWIPE_GAP_MS) return;           // too soon

  int dir;
  if (abs(moveUD) > abs(moveLR)) dir = moveUD > 0 ? 2 : 0;  // down : up
  else                           dir = moveLR > 0 ? 1 : 3;  // right : left
  dir = (dir + TURN) % 4;

  Bridge.notify("swiped", DIRECTIONS[dir]);
  flashLed(dir);
  lastSwipeTime = millis();
}

// the sensor has 4 little light sensors (up, down, left, right)
// i compare where the hand came in vs where it left to get the direction
void checkGesture() {
  int samples = readGestureReg(0xAE);

  // grab them 8 at a time so the sensor's memory doesn't fill up and lose some
  while (samples > 0) {
    int chunk = min(samples, 8);
    Wire1.beginTransmission(0x39);
    Wire1.write(0xFC);
    Wire1.endTransmission(false);
    Wire1.requestFrom(0x39, chunk * 4);

    for (int i = 0; i < chunk; i++) {
      if (Wire1.available() < 4) return;
      int u = Wire1.read();
      int d = Wire1.read();
      int l = Wire1.read();
      int r = Wire1.read();

      bool farEnough = u > MIN_LIGHT && d > MIN_LIGHT && l > MIN_LIGHT && r > MIN_LIGHT;
      if (farEnough) {
        lastHandTime = millis();  // hand's still there even if it's maxed out
      }

      // if any of them is maxed out the direction math gets thrown off, so skip it
      bool maxedOut = u >= MAX_LIGHT || d >= MAX_LIGHT || l >= MAX_LIGHT || r >= MAX_LIGHT;
      if (farEnough && !maxedOut) {
        addSample((u - d) * 100 / (u + d), (l - r) * 100 / (l + r));
      }
    }
    samples -= chunk;
  }

  // hand's gone so the swipe is done
  if (swiping && millis() - lastHandTime > 100) {
    finishSwipe();
  }
}

void setup() {
  pinMode(PIEZO_PIN, OUTPUT);
  for (int i = 0; i < 4; i++) {
    pinMode(LED_PINS[i], OUTPUT);
  }

  // quick check that all 4 leds are wired: red, blue, yellow, green
  for (int i = 0; i < 4; i++) {
    digitalWrite(LED_PINS[i], HIGH);
    delay(250);
    digitalWrite(LED_PINS[i], LOW);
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
