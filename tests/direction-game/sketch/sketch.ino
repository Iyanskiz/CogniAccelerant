// direction game: an led lights up, you swipe that way (or touch that pad),
// and the speaker tells you if you got it right or wrong

#include "Arduino_RouterBridge.h"
#include <Wire.h>
#include <Adafruit_APDS9960.h>

const int PIEZO_PIN = 9;
const int PIEZO_PIN_2 = 10;   // optional, see beep()
const int LED_PINS[4] = {2, 3, 4, 5};  // red, blue, yellow, green
const int LED_ON_MS = 400;

// touch settings (higher = need to press harder)
const int TOUCH_LEVEL = 20;
const int RELEASE_LEVEL = 10;
const int TOUCH_GAP_MS = 150;   // stops one tap counting twice

// swipe settings
const int HAND_START = 15;      // how close your hand has to be before it starts watching (lower = farther)
const int MIN_LIGHT = 10;       // below this there's no hand
const int MAX_LIGHT = 250;      // above this it's maxed out and can't tell direction
const int MIN_MOVE = 30;        // how far your hand has to move to count (real swipes are 100+)
const int MIN_SAMPLES = 4;      // less than this is probably just noise
const int EDGE_SAMPLES = 4;     // averages this many readings at the start and end
const int CLEAR_PERCENT = 130;  // the main direction has to be this % bigger than the sideways one
const int SWIPE_GAP_MS = 400;
const int MAX_SWIPE_MS = 1500;  // longer than this isn't a swipe, it's something sitting there

// these are the sensor's own directions. which led goes with which
// direction gets worked out by the calibration in python
const char* DIRECTIONS[4] = {"up", "right", "down", "left"};

// the sensor turns its own gain down if your hand keeps maxing it out,
// and back up if your hand is too faint (up to 8x for far hands). starts at 2x
const int GAIN_NAMES[4] = {1, 2, 4, 8};
int gainLevel = 1;

Adafruit_APDS9960 gesture;
bool touchOk = false;
bool gestureOk = false;
uint16_t lastTouched = 0;
unsigned long lastPadTime[12];
unsigned long lastSwipeTime = 0;

// for tracking a swipe from start to end
bool handHere = false;
unsigned long lastHandTime = 0;
unsigned long handStartTime = 0;
int handCount = 0;     // readings with a hand over it
int maxedCount = 0;    // readings where it was totally maxed out
int brightest = 0;
int sampleCount = 0;   // readings good enough to use
long firstUDSum = 0, firstLRSum = 0;
int lastUD[EDGE_SAMPLES], lastLR[EDGE_SAMPLES];

int litLed = -1;
unsigned long ledOnTime = 0;
int targetLed = -1;    // the led the game wants you to go for, stays on

// ---------- leds + piezo ----------

// 0 = red, 1 = blue, 2 = yellow, 3 = green (same for pads 0-3)
void flashLed(int led) {
  if (led < 0 || led > 3) return;
  if (litLed >= 0 && litLed != targetLed) digitalWrite(LED_PINS[litLed], LOW);
  digitalWrite(LED_PINS[led], HIGH);
  litLed = led;
  ledOnTime = millis();
}

// python calls this with 0-3 to light the target, or -1 to turn it off
void show_target(int led) {
  // leave it on if it's mid flash, the flash turns it off when it's done
  if (targetLed >= 0 && targetLed != litLed) digitalWrite(LED_PINS[targetLed], LOW);
  targetLed = (led >= 0 && led <= 3) ? led : -1;
  if (targetLed >= 0) digitalWrite(LED_PINS[targetLed], HIGH);
}

// uno q doesn't have tone() so i just flip the pin on and off really fast.
// D10 always does the opposite of D9, so a speaker wired between D9 and D10
// (instead of D9 and GND) gets double the push and is way louder
void beep(int freq, int ms) {
  if (freq <= 0) return;
  long halfWave = 500000L / freq;
  long waves = (long)freq * ms / 1000;
  for (long i = 0; i < waves; i++) {
    digitalWrite(PIEZO_PIN, HIGH);
    digitalWrite(PIEZO_PIN_2, LOW);
    delayMicroseconds(halfWave);
    digitalWrite(PIEZO_PIN, LOW);
    digitalWrite(PIEZO_PIN_2, HIGH);
    delayMicroseconds(halfWave);
  }
  digitalWrite(PIEZO_PIN_2, LOW);
}

// sound cues: 0 = right, 1 = wrong, 2 = try again, 3 = new round
// piezos are loudest around 2-4 kHz and really quiet down low, so everything sits up there
void play_sound(int kind) {
  if (kind == 0) {         // happy going-up chirp
    beep(2093, 90);
    beep(2637, 90);
    beep(3136, 180);
  } else if (kind == 1) {  // harsh going-down buzz
    for (int i = 0; i < 6; i++) {
      beep(1400, 35);
      beep(1000, 35);
    }
    beep(800, 200);
  } else if (kind == 2) {  // two quick blips, didn't catch that
    beep(2500, 50);
    delay(60);
    beep(2500, 50);
  } else if (kind == 3) {  // short tick, go!
    beep(3500, 50);
  }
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

// lets python ask which sensors started ok
String sensor_status() {
  return String(touchOk ? "touch ok" : "touch missing") + ", " + (gestureOk ? "gesture ok" : "gesture missing");
}

// ---------- touch sensor ----------

// the mpr121 forgets which register you asked for if the board sends a stop
// before the read, and the uno q does that, so every read starts at register 0.
// the adafruit library can't handle that, so this sets the chip up by hand.
// luckily the stuff we need (which pads are touched + how hard) starts at register 0

void writeTouchReg(uint8_t reg, uint8_t value) {
  Wire1.beginTransmission(0x5A);
  Wire1.write(reg);
  Wire1.write(value);
  Wire1.endTransmission();
}

bool touchStart() {
  Wire1.beginTransmission(0x5A);
  if (Wire1.endTransmission() != 0) return false;

  writeTouchReg(0x80, 0x63);  // reset
  delay(5);
  writeTouchReg(0x5E, 0x00);  // stop so it takes the settings

  for (int pad = 0; pad < 12; pad++) {
    writeTouchReg(0x41 + pad * 2, TOUCH_LEVEL);
    writeTouchReg(0x42 + pad * 2, RELEASE_LEVEL);
  }

  // filter settings, same ones the adafruit library uses
  writeTouchReg(0x2B, 0x01);
  writeTouchReg(0x2C, 0x01);
  writeTouchReg(0x2D, 0x0E);
  writeTouchReg(0x2E, 0x00);
  writeTouchReg(0x2F, 0x01);
  writeTouchReg(0x30, 0x05);
  writeTouchReg(0x31, 0x01);
  writeTouchReg(0x32, 0x00);
  writeTouchReg(0x33, 0x00);
  writeTouchReg(0x34, 0x00);
  writeTouchReg(0x35, 0x00);
  writeTouchReg(0x5B, 0x00);
  writeTouchReg(0x5C, 0x10);
  writeTouchReg(0x5D, 0x20);

  writeTouchReg(0x5E, 0x8C);  // start, all 12 pads on
  return true;
}

// registers 0-1 = which pads are touched, 4-27 = how much each pad sees,
// 30-41 = what each pad normally sees. reads all of it in one go
const int TOUCH_BYTES = 42;
uint8_t touchData[TOUCH_BYTES];

uint16_t readTouch(bool& haveStrength) {
  int got = Wire1.requestFrom(0x5A, TOUCH_BYTES);
  int n = 0;
  while (Wire1.available() && n < TOUCH_BYTES) {
    touchData[n++] = Wire1.read();
  }
  while (Wire1.available()) Wire1.read();
  haveStrength = n >= TOUCH_BYTES;
  if (got < 2 || n < 2) return 0;
  return (touchData[0] | (touchData[1] << 8)) & 0x0FFF;
}

// how much the pad changed from normal (bigger = pressed harder)
int touchStrength(int pad) {
  int filtered = touchData[4 + pad * 2] | ((touchData[5 + pad * 2] & 0x03) << 8);
  int baseline = touchData[30 + pad] << 2;
  return baseline - filtered;
}

// how much the gesture sensor saw since python last asked, so a round with
// no answer shows whether the sensor noticed a hand at all
long rawReadings = 0;
int rawPeak = 0;

String gesture_peek() {
  String result = String(rawReadings) + " readings, strongest " + String(rawPeak) +
                  ", gain " + String(GAIN_NAMES[gainLevel]) + "x";
  rawReadings = 0;
  rawPeak = 0;
  return result;
}

// lets python check the touch chip is really sending numbers
String touch_check() {
  bool haveStrength;
  readTouch(haveStrength);
  if (!haveStrength) return "only got the touched/not touched part";
  int filtered = touchData[4] | ((touchData[5] & 0x03) << 8);
  return "pad 0 reads " + String(filtered) + ", normal is " + String(touchData[30] << 2);
}

// ---------- gesture sensor ----------

uint8_t readGestureReg(uint8_t reg) {
  Wire1.beginTransmission(0x39);
  Wire1.write(reg);
  Wire1.endTransmission(false);
  Wire1.requestFrom(0x39, 1);
  return Wire1.available() ? Wire1.read() : 0;
}

void writeGestureReg(uint8_t reg, uint8_t value) {
  Wire1.beginTransmission(0x39);
  Wire1.write(reg);
  Wire1.write(value);
  Wire1.endTransmission();
}

// even with no hand, each light sensor picks up a bit of light bouncing off
// stuff nearby. at higher gain that was enough to look like a hand that never
// left, so no swipe ever finished. this learns that background level so it can
// be taken off every reading
const int LEARN_SAMPLES = 16;
long floor16[4] = {0, 0, 0, 0};   // background level x16 (so it can creep smoothly)
long learnSum[4] = {0, 0, 0, 0};
int learnLeft = LEARN_SAMPLES;

void relearnFloor() {
  learnLeft = LEARN_SAMPLES;
  for (int c = 0; c < 4; c++) learnSum[c] = 0;
}

// gain lives in bits 5-6 of register 0xA3
void setGain(int level) {
  gainLevel = constrain(level, 0, 3);
  uint8_t value = readGestureReg(0xA3);
  value = (value & ~0x60) | (gainLevel << 5);
  writeGestureReg(0xA3, value);
  relearnFloor();  // background level changes with the gain
}

void addSample(int ud, int lr) {
  if (sampleCount < EDGE_SAMPLES) {
    firstUDSum += ud;
    firstLRSum += lr;
  }
  lastUD[sampleCount % EDGE_SAMPLES] = ud;
  lastLR[sampleCount % EDGE_SAMPLES] = lr;
  sampleCount++;
}

void resetSwipe() {
  handHere = false;
  handCount = 0;
  maxedCount = 0;
  brightest = 0;
  sampleCount = 0;
  firstUDSum = 0;
  firstLRSum = 0;
}

void finishSwipe() {
  // average the first few and last few readings so one bad one doesn't flip it
  int moveUD = 0, moveLR = 0;
  if (sampleCount > 0) {
    int n = min(sampleCount, EDGE_SAMPLES);
    long lastUDSum = 0, lastLRSum = 0;
    for (int i = 0; i < n; i++) {
      lastUDSum += lastUD[i];
      lastLRSum += lastLR[i];
    }
    moveUD = (lastUDSum - firstUDSum) / n;
    moveLR = (lastLRSum - firstLRSum) / n;
  }

  // a couple of readings is just a flicker of light, not a hand, so ignore it quietly
  bool flicker = handCount < MIN_SAMPLES;

  // lets python print the numbers so you can tune the settings
  if (!flicker) {
    Bridge.notify("swipe_info", moveUD, moveLR, sampleCount, GAIN_NAMES[gainLevel], brightest);
  }

  bool tooFew = sampleCount < MIN_SAMPLES;
  bool tooSmall = abs(moveUD) < MIN_MOVE && abs(moveLR) < MIN_MOVE;
  bool tooSoon = millis() - lastSwipeTime < SWIPE_GAP_MS;

  // a diagonal swipe could go either way, so don't guess
  int bigger = max(abs(moveUD), abs(moveLR));
  int smaller = min(abs(moveUD), abs(moveLR));
  bool unclear = bigger * 100 < smaller * CLEAR_PERCENT;

  // fix the gain for next time
  if (flicker) {
    // not a real hand, leave the gain alone
  } else if (maxedCount * 3 > handCount && gainLevel > 0) {
    setGain(gainLevel - 1);
  } else if (brightest < 60 && gainLevel < 3) {
    setGain(gainLevel + 1);
  }

  resetSwipe();

  if (tooSoon || flicker) return;
  if (tooFew || tooSmall || unclear) {
    Bridge.notify("swipe_missed", tooFew ? "too close, lift your hand higher" : tooSmall ? "too small" : "went diagonal");
    return;
  }

  int dir;
  if (abs(moveUD) > abs(moveLR)) dir = moveUD > 0 ? 2 : 0;  // down : up
  else                           dir = moveLR > 0 ? 1 : 3;  // right : left
  // python matches this to an led using the calibration and flashes the right one
  Bridge.notify("swiped", DIRECTIONS[dir]);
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
    if (Wire1.available() < 4) return;
    int raw[4];
    for (int c = 0; c < 4; c++) raw[c] = Wire1.read();  // up, down, left, right
    int rawStrongest = max(max(raw[0], raw[1]), max(raw[2], raw[3]));
    rawReadings++;
    rawPeak = max(rawPeak, rawStrongest);

    // first few readings after starting (or a gain change) are just the background
    if (learnLeft > 0) {
      for (int c = 0; c < 4; c++) learnSum[c] += raw[c];
      learnLeft--;
      if (learnLeft == 0) {
        for (int c = 0; c < 4; c++) floor16[c] = learnSum[c] * 16 / LEARN_SAMPLES;
      }
      continue;
    }

    // take the background off so only the hand is left
    int v[4];
    for (int c = 0; c < 4; c++) v[c] = max(0, raw[c] - (int)(floor16[c] / 16));
    int strongest = max(max(v[0], v[1]), max(v[2], v[3]));

    if (strongest <= MIN_LIGHT) {
      // no hand, so let the background level slowly follow any changes
      for (int c = 0; c < 4; c++) floor16[c] += raw[c] - floor16[c] / 16;
      continue;
    }

    if (!handHere) handStartTime = millis();
    handHere = true;
    lastHandTime = millis();
    handCount++;
    brightest = max(brightest, rawStrongest);

    // a real swipe is over in well under a second. if a "hand" has been there
    // this long, it's something sitting there (or the background changed),
    // so learn it as the new background and start fresh
    if (millis() - handStartTime > MAX_SWIPE_MS) {
      resetSwipe();
      relearnFloor();
      continue;
    }

    // even one maxed out sensor squashes the difference between them and makes
    // the swipe look like it went nowhere, so skip any reading with one
    bool maxedOut = raw[0] >= MAX_LIGHT || raw[1] >= MAX_LIGHT || raw[2] >= MAX_LIGHT || raw[3] >= MAX_LIGHT;
    if (maxedOut) {
      maxedCount++;
    } else {
      // the start and end of a swipe only cover one side of the sensor,
      // and those are the readings that show direction best, so keep them
      int ud = v[0] + v[1] > 0 ? (v[0] - v[1]) * 100 / (v[0] + v[1]) : 0;
      int lr = v[2] + v[3] > 0 ? (v[2] - v[3]) * 100 / (v[2] + v[3]) : 0;
      addSample(ud, lr);
    }
  }

  // hand's gone so the swipe is done
  if (handHere && millis() - lastHandTime > 100) {
    finishSwipe();
  }
}

// ---------- main ----------

void setup() {
  pinMode(PIEZO_PIN, OUTPUT);
  pinMode(PIEZO_PIN_2, OUTPUT);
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
  touchOk = touchStart();

  gestureOk = gesture.begin(10, APDS9960_AGAIN_4X, 0x39, &Wire1);
  if (gestureOk) {
    // these are the settings that caught swipes best. cranking the light pulses
    // up for more range made it stop seeing hands at all
    gesture.setLED(APDS9960_LEDDRIVE_100MA, APDS9960_LEDBOOST_100PCNT);
    gesture.setProxGain(APDS9960_PGAIN_4X);
    gesture.setGestureProximityThreshold(HAND_START);
    gesture.enableProximity(true);
    gesture.enableGesture(true);
    setGain(gainLevel);
  }

  Bridge.begin();
  Bridge.provide_safe("scan_i2c", scan_i2c);
  Bridge.provide_safe("beep", beep);
  Bridge.provide_safe("sensor_status", sensor_status);
  Bridge.provide_safe("touch_check", touch_check);
  Bridge.provide_safe("show_target", show_target);
  Bridge.provide_safe("gesture_peek", gesture_peek);
  Bridge.provide_safe("flash_led", flashLed);
  Bridge.provide_safe("play_sound", play_sound);
}

void loop() {
  // only report a pad when it first gets pressed
  // if 2 pads get hit at once, pick the one pressed harder
  if (touchOk) {
    bool haveStrength;
    uint16_t now = readTouch(haveStrength);
    uint16_t justPressed = now & ~lastTouched;

    int bestPad = -1;
    int bestChange = -10000;
    for (int pad = 0; pad < 12; pad++) {
      if (justPressed & (1 << pad)) {
        // if the full read didn't fit, just go with the lowest pad
        int change = haveStrength ? touchStrength(pad) : -pad;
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
    if (litLed != targetLed) digitalWrite(LED_PINS[litLed], LOW);
    litLed = -1;
  }

  delay(10);
}
