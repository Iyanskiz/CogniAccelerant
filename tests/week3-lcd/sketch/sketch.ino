// week 3 sketch: runs the 16x2 lcd so python can show the score on it
// talks to the lcd directly so there's no library to install

#include "Arduino_RouterBridge.h"

const int LCD_RS = 7;
const int LCD_E = 8;
const int LCD_DATA[4] = {10, 11, 12, 13};  // lcd DB4, DB5, DB6, DB7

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

void lcd_show(String top, String bottom) {
  lcdLine(0, top);
  lcdLine(1, bottom);
}

void setup() {
  lcdStart();
  lcd_show("CogniAccelerant", "starting up...");

  Bridge.begin();
  Bridge.provide_safe("lcd_show", lcd_show);
}

void loop() {
  delay(10);
}
