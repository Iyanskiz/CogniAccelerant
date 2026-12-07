# All parts test

Runs everything at once: LEDs, piezo, touch pads, gesture sensor and the LCD. The LCD shows what the sensors pick up, so you can test without watching the console.

Use this one instead of running the week 2 and week 3 tests separately.

## Hook-up

| Part | Pin |
| --- | --- |
| Red, blue, yellow, green LEDs | D2, D3, D4, D5 (each through a 180Ω resistor to GND) |
| Piezo | D9 and GND |
| Gesture + touch sensors | Qwiic port (UNO Q → APDS9960 → MPR121) |
| LCD | see the table in `tests/week3-lcd/README.md` (RS D7, E D8, DB4-DB7 D10-D13, R/W to GND) |

## Libraries

Add these in App Lab before running:

- Adafruit MPR121
- Adafruit APDS9960 Library
- Adafruit BusIO

## What you should see

1. LCD: "checking LEDs..." while the LEDs light up one at a time (red, blue, yellow, green)
2. LCD: "Touch: OK / Gesture: OK" (says "missing" if a sensor isn't found)
3. A half second beep, then the LCD says "Found 2 sensors / Swipe or touch!"
4. Swipe over the sensor: its LED flashes and the LCD says something like "Swiped left / UD 3 LR -64"
5. Touch a pad: its LED flashes and the LCD says "Touched pad 0"

The console prints a line for every swipe, even missed ones:

```
  up/down 3, left/right -64, 9 readings, gain 4x
Swiped left
```

## If something's off

LCD:
- Backlight on but nothing at all, not even "checking LEDs": contrast. Connect V0 straight to GND (skip the resistor)
- Top row is solid boxes: the LCD isn't starting. Check RS, E, DB4-DB7, and that R/W is on GND
- Random letters: one of DB4-DB7 is in the wrong pin

Swipes:
- "Miss: too close": your hand maxed out the sensor. The gain drops by itself after each one, so swipe a couple more times or keep your hand a little higher
- "Miss: too small": it saw you but couldn't tell the direction. Swipe all the way across in one smooth move, or lower `MIN_MOVE` in `sketch.ino`
- Nothing shows up at all when you swipe: get closer or go slower, or lower `HAND_START`
- Swipes wrong every time (like up always says right): change `TURN` in `sketch.ino` to 1, 2 or 3

Touch:
- Pads go off by themselves: raise `TOUCH_LEVEL` and `RELEASE_LEVEL`. Missing touches: lower them
- Don't touch the pads while it starts up
