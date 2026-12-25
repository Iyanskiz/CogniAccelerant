// cogniaccelerant games: the leds show you a direction (or a whole sequence),
// you swipe that way (or touch that pad), and the speaker tells you how you did

#include "Arduino_RouterBridge.h"
#include <Wire.h>
#include <Adafruit_APDS9960.h>

// the lcd and the louder speaker hookup both want D10 (it's lcd DB4), so it's one or
// the other. with the lcd on, the piezo goes between D9 and GND (a bit quieter).
// set this to false to unplug the lcd and get the louder D9 + D10 speaker back
const bool USE_LCD = true;

const int PIEZO_PIN = 9;
const int PIEZO_PIN_2 = USE_LCD ? -1 : 10;   // -1 = not used, see beep()
const int LED_PINS[4] = {2, 3, 4, 5};  // red, blue, yellow, green

// lcd pins, same as tests/week3-lcd (R/W goes to GND)
const int LCD_RS = 7;
const int LCD_E = 8;
const int LCD_DATA[4] = {10, 11, 12, 13};  // lcd DB4, DB5, DB6, DB7
const int LED_ON_MS = 400;

// touch settings (higher = need to press harder)
const int TOUCH_LEVEL = 20;
const int RELEASE_LEVEL = 10;
const int TOUCH_GAP_MS = 150;   // stops one tap counting twice

// swipe settings
const int HAND_START = 15;      // how close your hand has to be before it starts watching (lower = farther)
const int MIN_LIGHT = 10;       // below this there's no hand
const int MAX_LIGHT = 250;      // above this it's maxed out and can't tell direction
const int MIN_MOVE = 45;        // how far your hand has to move to count (good swipes are 100+,
                                // the ones that came out wrong were all under 50)
const int MIN_SAMPLES = 3;      // less than this is probably just noise
const int MIN_BRIGHT = 16;      // a hand fainter than this (x the gain) is too far away to read the direction
const int EDGE_SAMPLES = 4;     // averages this many readings at the start and end
const int SWIPE_GAP_MS = 250;   // shortest time between 2 swipes
const int HAND_GONE_MS = 60;    // no hand for this long = the swipe is over
const int MAX_SWIPE_MS = 1500;  // longer than this isn't a swipe, it's something sitting there

// the sketch only measures which way the hand moved (up/down and left/right numbers).
// python compares that with what it learned in calibration to pick the led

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
int firstUD[EDGE_SAMPLES], firstLR[EDGE_SAMPLES];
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
  bool twoPins = PIEZO_PIN_2 >= 0;   // off when the lcd has D10
  for (long i = 0; i < waves; i++) {
    digitalWrite(PIEZO_PIN, HIGH);
    if (twoPins) digitalWrite(PIEZO_PIN_2, LOW);
    delayMicroseconds(halfWave);
    digitalWrite(PIEZO_PIN, LOW);
    if (twoPins) digitalWrite(PIEZO_PIN_2, HIGH);
    delayMicroseconds(halfWave);
  }
  if (twoPins) digitalWrite(PIEZO_PIN_2, LOW);
}

// ---------- lcd ----------
// same lcd code as tests/week3-lcd, talks to the lcd directly so there's no library

// little arrows for the trend, python sends "\x01" for up and "\x02" for down
byte upArrow[8]   = {0b00100, 0b01110, 0b10101, 0b00100, 0b00100, 0b00100, 0b00100, 0b00000};
byte downArrow[8] = {0b00100, 0b00100, 0b00100, 0b00100, 0b10101, 0b01110, 0b00100, 0b00000};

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
  delay(50);  // lcd needs a sec after power on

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

// python calls this to show 2 lines (16 letters each). takes about 7 ms
void lcd_show(String top, String bottom) {
  if (!USE_LCD) return;
  lcdLine(0, top);
  lcdLine(1, bottom);
}

void clearGesture();

// slides smoothly from one pitch to another, for laser / power up type sounds
void sweep(int fromFreq, int toFreq, int ms) {
  const int STEP_MS = 6;
  int steps = max(1, ms / STEP_MS);
  for (int i = 0; i < steps; i++) {
    beep(fromFreq + (long)(toFreq - fromFreq) * i / steps, STEP_MS);
  }
}

// a note that wobbles a little, sounds more like a real instrument than a flat beep
void wobble(int freq, int ms) {
  const int STEP_MS = 15;
  for (int t = 0; t < ms; t += STEP_MS) {
    beep(freq + ((t / STEP_MS) % 2 ? 60 : -60), STEP_MS);
  }
}

// sound effects:
// 0 = right, 1 = wrong, 2 = try again, 3 = go, 4 = level up, 5 = game over,
// 6 = new game, 7 = new best score
// the loudness test showed this piezo is loudest at 4500 Hz, so everything sits
// around 3.5-5.3 kHz. the sensor can't be read while a sound plays, so the ones
// that happen mid-game are kept short
void play_sound(int kind) {
  if (kind == 0) {         // coin pickup: quick jump up then a sparkle
    beep(3951, 45);
    sweep(4435, 5274, 90);
  } else if (kind == 1) {  // sad slide: two slides down
    sweep(4699, 3951, 130);
    delay(30);
    sweep(4435, 3520, 220);
  } else if (kind == 2) {  // bip-bip, didn't catch that
    beep(4435, 35);
    delay(40);
    beep(4699, 35);
  } else if (kind == 3) {  // laser zip, go!
    sweep(3729, 5274, 60);
  } else if (kind == 4) {  // level up: arpeggio up with a wobbly last note
    beep(3520, 60);
    beep(4186, 60);
    beep(4699, 60);
    wobble(5274, 200);
  } else if (kind == 5) {  // game over: slow notes falling, then a long slide down
    beep(5274, 150);
    delay(40);
    beep(4699, 150);
    delay(40);
    beep(4186, 150);
    delay(40);
    sweep(4186, 3300, 500);
  } else if (kind == 6) {  // new game: power up whoosh
    sweep(3300, 5274, 350);
    beep(4699, 80);
  } else if (kind == 7) {  // new best: little fanfare
    beep(4435, 90);
    beep(4435, 90);
    beep(4435, 90);
    wobble(5274, 350);
  }
  clearGesture();
}

// every led has its own note for the sequence game (A#, C, D, E, right around the
// piezo's loudest pitch)
const int LED_NOTES[4] = {3729, 4186, 4699, 5274};  // red, blue, yellow, green

// all 4 leds on (1) or off (0), for the "get ready" and "game over" flashes
void show_all(int on) {
  for (int i = 0; i < 4; i++) digitalWrite(LED_PINS[i], on ? HIGH : LOW);
  if (!on) targetLed = -1;
}

// lights an led and plays its note at the same time
void play_note(int led, int ms) {
  if (led < 0 || led > 3) return;
  digitalWrite(LED_PINS[led], HIGH);
  beep(LED_NOTES[led], ms);
  if (led != targetLed) digitalWrite(LED_PINS[led], LOW);
  clearGesture();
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
    firstUD[sampleCount] = ud;
    firstLR[sampleCount] = lr;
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
}

// where the hand is at the start vs the end (the 4 sensors compared to each other).
// a fast swipe only gives a handful of readings, so it uses the first and last third
// instead of always 4, otherwise the start and end overlap and it looks like no movement
void edgeMove(int& moveUD, int& moveLR) {
  moveUD = 0;
  moveLR = 0;
  if (sampleCount < 2) return;
  int n = constrain(sampleCount / 3, 1, EDGE_SAMPLES);
  long sumUD = 0, sumLR = 0;
  for (int k = 0; k < n; k++) {
    int last = (sampleCount - 1 - k) % EDGE_SAMPLES;
    sumUD += lastUD[last] - firstUD[k];
    sumLR += lastLR[last] - firstLR[k];
  }
  moveUD = sumUD / n;
  moveLR = sumLR / n;
}

void finishSwipe() {
  // (i tried also timing which sensor saw the hand first, but when that was used
  // it got the direction wrong, so a swipe it can't read just gets asked again)
  int moveUD, moveLR;
  edgeMove(moveUD, moveLR);

  // a couple of readings is just a flicker of light, not a hand, so ignore it quietly
  bool flicker = handCount < MIN_SAMPLES;

  int usedGain = GAIN_NAMES[gainLevel];
  bool tooSmall = (long)moveUD * moveUD + (long)moveLR * moveLR < (long)MIN_MOVE * MIN_MOVE;
  bool tooSoon = millis() - lastSwipeTime < SWIPE_GAP_MS;

  // fix the gain for next time
  if (flicker) {
    // not a real hand, leave the gain alone
  } else if (maxedCount * 3 > handCount && gainLevel > 0) {
    setGain(gainLevel - 1);
  } else if (brightest < 60 && gainLevel < 3) {
    setGain(gainLevel + 1);
  }

  int readings = handCount;
  int peak = brightest;
  resetSwipe();

  if (tooSoon || flicker) return;
  // a really faint hand gives junk directions (one at brightness 26 got read as
  // the complete wrong way), so ask for it again instead of guessing
  // the readings get smaller at lower gain, so the cutoff does too (a hand at 25
  // on 1x gain was read right, a hand at 26 on 2x was junk)
  if (peak < MIN_BRIGHT * usedGain) {
    Bridge.notify("swipe_missed", "too far away, come a bit closer", moveUD, moveLR, readings, usedGain, peak);
    return;
  }
  if (tooSmall) {
    Bridge.notify("swipe_missed", "too small, swipe all the way across", moveUD, moveLR, readings, usedGain, peak);
    return;
  }

  // python matches this to the closest led
  Bridge.notify("swiped", moveUD, moveLR, readings, usedGain, peak);
  lastSwipeTime = millis();
}

// the sensor has 4 little light sensors (up, down, left, right)
// i compare where the hand came in vs where it left to get the direction
// grabs up to 8 readings in one go instead of one at a time, so the sketch keeps
// up with fast swipes (the sensor takes about 300 readings a second)
const int BURST = 8;
uint8_t burst[BURST * 4];
int burstLeft = 0;
int burstPos = 0;

bool nextReading(int raw[4]) {
  if (burstLeft == 0) {
    int samples = min((int)readGestureReg(0xAE), BURST);
    if (samples == 0) return false;
    Wire1.beginTransmission(0x39);
    Wire1.write(0xFC);
    Wire1.endTransmission(false);
    Wire1.requestFrom(0x39, samples * 4);
    int n = 0;
    while (Wire1.available() && n < samples * 4) burst[n++] = Wire1.read();
    burstLeft = n / 4;
    burstPos = 0;
    if (burstLeft == 0) return false;
  }
  for (int c = 0; c < 4; c++) raw[c] = burst[burstPos * 4 + c];  // up, down, left, right
  burstPos++;
  burstLeft--;
  return true;
}

// throws away whatever piled up in the sensor while the sketch was busy
// (like playing a sound), so an old half-swipe can't count as a new one
void clearGesture() {
  if (!gestureOk) return;
  writeGestureReg(0xAB, readGestureReg(0xAB) | 0x04);  // bit 2 of GCONF4 empties the memory
  burstLeft = 0;
  resetSwipe();
}

void checkGesture() {
  int raw[4];
  // at most 4 bursts per loop so the touch pads still get checked
  for (int i = 0; i < BURST * 4 && nextReading(raw); i++) {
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
  if (handHere && millis() - lastHandTime > HAND_GONE_MS) {
    finishSwipe();
  }
}

// ---------- main ----------

void setup() {
  pinMode(PIEZO_PIN, OUTPUT);
  if (PIEZO_PIN_2 >= 0) pinMode(PIEZO_PIN_2, OUTPUT);
  for (int i = 0; i < 4; i++) {
    pinMode(LED_PINS[i], OUTPUT);
  }

  if (USE_LCD) {
    lcdStart();
    lcd_show("CogniAccelerant", "starting up...");
  }

  // quick check that all 4 leds are wired: red, blue, yellow, green
  for (int i = 0; i < 4; i++) {
    digitalWrite(LED_PINS[i], HIGH);
    delay(250);
    digitalWrite(LED_PINS[i], LOW);
  }

  Wire1.begin();  // Wire1 = the qwiic port
  Wire1.setClock(400000);  // both sensors can talk 4x faster than the default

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
  Bridge.provide_safe("play_note", play_note);
  Bridge.provide_safe("show_all", show_all);
  Bridge.provide_safe("lcd_show", lcd_show);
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

  delay(2);
}
