# Week 3: LCD test

Gets the 16x2 LCD (TC1602A) working and shows a score with a trend arrow, like the game will.

This LCD has 16 pins and no I2C board on the back. That's good for the UNO Q because the LCD only listens and never sends 5V back into the board's 3.3V pins.

## Hook-up

Pin 1 is VSS on the right side when you look at the back.

| LCD pin | Goes to |
|---|---|
| 1 VSS | GND |
| 2 VDD | 5V |
| 3 V0 | 1kΩ resistor to GND (sets the contrast) |
| 4 RS | D7 |
| 5 R/W | GND (keep this on GND) |
| 6 E | D8 |
| 7-10 DB0-DB3 | nothing |
| 11 DB4 | D10 |
| 12 DB5 | D11 |
| 13 DB6 | D12 |
| 14 DB7 | D13 |
| 15 LED+ | 180Ω resistor to 5V |
| 16 LED- | GND |

The LEDs (D2-D5) and piezo (D9) stay where they are.

## What you should see

1. "CogniAccelerant / starting up..." when the sketch starts
2. "LCD works! / 16x2 TC1602A" for 3 seconds
3. Fake scores every 2 seconds, like `Score:6   Hi:6` and `Trend: ↑ better`. The trend looks at your last 3 games vs the 3 before

## If something's off

- Backlight on but no letters: contrast is off. Try a 2.2kΩ or 470Ω instead of the 1kΩ on V0, or a 10k potentiometer
- Top row is all solid boxes: the LCD has power but never started. Check RS, E and DB4-DB7, and that R/W is on GND
- Random letters: one of DB4-DB7 is in the wrong pin
- No backlight: swap LED+ and LED-
