// all parts test: leds, piezo, touch pads, gesture sensor and the lcd all running at once
// the lcd shows whatever the sensors pick up so you don't need to watch the console

#include "Arduino_RouterBridge.h"
#include <Wire.h>
#include <Adafruit_MPR121.h>
#include <Adafruit_APDS9960.h>

const int PIEZO_PIN = 9;
const int LED_PINS[4] = {2, 3, 4, 5};  // red, blue, yellow, green
const int LED_ON_MS = 200;

const int LCD_RS = 7;
const int LCD_E = 8;
const int LCD_DATA[4] = {10, 11, 12, 13};  // lcd DB4, DB5, DB6, DB7

// touch settings (higher = need to press harder)
const int TOUCH_LEVEL = 20;
const int RELEASE_LEVEL = 10;
const int TOUCH_GAP_MS = 150;   // stops one tap counting twice

// swipe settings
const int HAND_START = 15;      // how close your hand has to be before it starts watching (lower = farther)
const int MIN_LIGHT = 5;        // below this there's no hand
const int MAX_LIGHT = 250;      // above this it's maxed out and can't tell direction
const int MIN_MOVE = 20;        // how far your hand has to move to count
const int MIN_SAMPLES = 3;      // less than this is probably just noise
const int EDGE_SAMPLES = 3;     // averages this many readings at the start and end
const int SWIPE_GAP_MS = 400;

// if every swipe comes out turned the wrong way, try 1, 2 or 3
// (it's how many quarter turns the sensor is rotated)
const int TURN = 0;

const char* DIRECTIONS[4] = {"up", "right", "down", "left"};

// the sensor turns its own gain down if your hand keeps maxing it out,
// and back up if your hand is too faint. starts at 4x
const int GAIN_NAMES[4] = {1, 2, 4, 8};
int gainLevel = 2;

// little arrows for the trend later, python sends "\x01" for up and "\x02" for down
byte upArrow[8]   = {0b00100, 0b01110, 0b10101, 0b00100, 0b00100, 0b00100, 0b00100, 0b00000};
byte downArrow[8] = {0b00100, 0b00100, 0b00100, 0b00100, 0b10101, 0b01110, 0b00100, 0b00000};

Adafruit_MPR121 touch;
Adafruit_APDS9960 gesture;
bool touchOk = false;
bool gestureOk = false;
uint16_t lastTouched = 0;
unsigned long lastPadTime[12];
unsigned long lastSwipeTime = 0;

// for tracking a swipe from start to end
bool handHere = false;
unsigned long lastHandTime = 0;
int handCount = 0;     // readings with a hand over it
int maxedCount = 0;    // readings where it was totally maxed out
int brightest = 0;
int sampleCount = 0;   // readings good enough to use
long firstUDSum = 0, firstLRSum = 0;
int lastUD[EDGE_SAMPLES], lastLR[EDGE_SAMPLES];

int litLed = -1;
unsigned long ledOnTime = 0;

// ---------- lcd ----------

// the lcd only reads 4 bits at a time, it grabs them when E pulses
void lcdSend4(byte bits) {
  for (int i = 0; i < 4; i++) {
    digitalWrite(LCD_DATA[i], ((bits >> i) & 1) ? HIGH : LOW);
  }
  digitalWrite(LCD_E, HIGH);
  delayMicroseconds(1);
  digitalWrite(LCD_E, LOW);
  delayMicroseconds(100);
}

// RS low = command, RS high = a letter to show
void lcdSend(byte value, bool isLetter) {
  digitalWrite(LCD_RS, isLetter ? HIGH : LOW);
  lcdSend4(value >> 4);
  lcdSend4(value & 0x0F);
}

void lcdMakeChar(int slot, byte shape[8]) {
  lcdSend(0x40 | (slot << 3), false);
  for (int i = 0; i < 8; i++) {
    lcdSend(shape[i], true);
  }
}

void lcdStart() {
  pinMode(LCD_RS, OUTPUT);
  pinMode(LCD_E, OUTPUT);
  for (int i = 0; i < 4; i++) {
    pinMode(LCD_DATA[i], OUTPUT);
  }
  digitalWrite(LCD_RS, LOW);
  digitalWrite(LCD_E, LOW);
  delay(100);  // lcd needs a sec after power on

  // the startup steps from the lcd's datasheet to get it into 4 bit mode
  lcdSend4(0x03);
  delay(5);
  lcdSend4(0x03);
  delay(5);
  lcdSend4(0x03);
  delayMicroseconds(150);
  lcdSend4(0x02);

  lcdSend(0x28, false);  // 2 lines
  lcdSend(0x0C, false);  // screen on, no cursor
  lcdSend(0x06, false);  // move right after each letter
  lcdMakeChar(1, upArrow);
  lcdMakeChar(2, downArrow);
  lcdSend(0x01, false);  // clear
  delay(2);
}

void lcdLine(int row, String text) {
  lcdSend(row == 0 ? 0x80 : 0xC0, false);
  // fill the rest with spaces so old letters don't stick around
  for (int i = 0; i < 16; i++) {
    lcdSend(i < (int)text.length() ? text[i] : ' ', true);
  }
}

void lcd_show(String top, String bottom) {
  lcdLine(0, top);
  lcdLine(1, bottom);
}

// ---------- leds + piezo ----------

// up = red, right = blue, down = yellow, left = green (same for pads 0-3)
void flashLed(int led) {
  if (led < 0 || led > 3) return;
  if (litLed >= 0) digitalWrite(LED_PINS[litLed], LOW);
  digitalWrite(LED_PINS[led], HIGH);
  litLed = led;
  ledOnTime = millis();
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

// checks every address on the qwiic port and reports what answers
void scan_i2c() {
  for (int addr = 1; addr < 127; addr++) {
    Wire1.beginTransmission(addr);
    if (Wire1.endTransmission() == 0) {
      Bridge.notify("i2c_found", addr);
    }
  }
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

// gain lives in bits 5-6 of register 0xA3
void setGain(int level) {
  gainLevel = constrain(level, 0, 3);
  uint8_t value = readGestureReg(0xA3);
  value = (value & ~0x60) | (gainLevel << 5);
  writeGestureReg(0xA3, value);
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

  // lets python print the numbers so you can tune the settings
  Bridge.notify("swipe_info", moveUD, moveLR, sampleCount, GAIN_NAMES[gainLevel]);

  bool tooFew = sampleCount < MIN_SAMPLES;
  bool tooSmall = abs(moveUD) < MIN_MOVE && abs(moveLR) < MIN_MOVE;
  bool tooSoon = millis() - lastSwipeTime < SWIPE_GAP_MS;

  // fix the gain for next time
  if (maxedCount * 2 > handCount && gainLevel > 0) {
    setGain(gainLevel - 1);
  } else if (brightest < 100 && gainLevel < 3) {
    setGain(gainLevel + 1);
  }

  // reset for the next swipe
  handHere = false;
  handCount = 0;
  maxedCount = 0;
  brightest = 0;
  sampleCount = 0;
  firstUDSum = 0;
  firstLRSum = 0;

  if (tooSoon) return;
  if (tooFew || tooSmall) {
    lcd_show(tooFew ? "Miss: too close" : "Miss: too small",
             "UD " + String(moveUD) + " LR " + String(moveLR));
    return;
  }

  int dir;
  if (abs(moveUD) > abs(moveLR)) dir = moveUD > 0 ? 2 : 0;  // down : up
  else                           dir = moveLR > 0 ? 1 : 3;  // right : left
  dir = (dir + TURN) % 4;

  Bridge.notify("swiped", DIRECTIONS[dir]);
  flashLed(dir);
  lcd_show("Swiped " + String(DIRECTIONS[dir]),
           "UD " + String(moveUD) + " LR " + String(moveLR));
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
    int u = Wire1.read();
    int d = Wire1.read();
    int l = Wire1.read();
    int r = Wire1.read();

    bool farEnough = u > MIN_LIGHT && d > MIN_LIGHT && l > MIN_LIGHT && r > MIN_LIGHT;
    if (!farEnough) continue;

    handHere = true;
    lastHandTime = millis();
    handCount++;
    brightest = max(brightest, max(max(u, d), max(l, r)));

    // all 4 maxed out means it can't tell anything, so skip it
    bool maxedOut = u >= MAX_LIGHT && d >= MAX_LIGHT && l >= MAX_LIGHT && r >= MAX_LIGHT;
    if (maxedOut) {
      maxedCount++;
    } else {
      addSample((u - d) * 100 / (u + d), (l - r) * 100 / (l + r));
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
  for (int i = 0; i < 4; i++) {
    pinMode(LED_PINS[i], OUTPUT);
  }

  lcdStart();
  lcd_show("CogniAccelerant", "checking LEDs...");

  // quick check that all 4 leds are wired: red, blue, yellow, green
  for (int i = 0; i < 4; i++) {
    digitalWrite(LED_PINS[i], HIGH);
    delay(250);
    digitalWrite(LED_PINS[i], LOW);
  }

  lcd_show("CogniAccelerant", "starting sensors");
  Wire1.begin();  // Wire1 = the qwiic port

  // don't touch the pads while it starts up
  touchOk = touch.begin(0x5A, &Wire1);
  if (touchOk) {
    touch.setThresholds(TOUCH_LEVEL, RELEASE_LEVEL);
  }

  gestureOk = gesture.begin(10, APDS9960_AGAIN_4X, 0x39, &Wire1);
  if (gestureOk) {
    gesture.setLED(APDS9960_LEDDRIVE_100MA, APDS9960_LEDBOOST_300PCNT);
    gesture.setProxGain(APDS9960_PGAIN_8X);
    gesture.setGestureProximityThreshold(HAND_START);
    gesture.enableProximity(true);
    gesture.enableGesture(true);
    setGain(gainLevel);
  }

  lcd_show(touchOk ? "Touch: OK" : "Touch: missing", gestureOk ? "Gesture: OK" : "Gesture: missing");

  Bridge.begin();
  Bridge.provide_safe("scan_i2c", scan_i2c);
  Bridge.provide_safe("beep", beep);
  Bridge.provide_safe("lcd_show", lcd_show);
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
      lcd_show("Touched pad " + String(bestPad), "");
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
