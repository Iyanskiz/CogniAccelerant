# Week 2: sensor test

Makes sure both sensors and the piezo work before the game uses them. To test the LCD at the same time, use `tests/all-parts` instead.

## Hook-up

1. Chain the Qwiic cables: UNO Q → APDS9960 → MPR121
2. Piezo: one leg to D9, the other to GND
3. LEDs (optional): same as week 1, red D2, blue D3, yellow D4, green D5, each through a 180Ω resistor to GND

## Libraries

Add these in App Lab before running:

- Adafruit MPR121
- Adafruit APDS9960 Library
- Adafruit BusIO

## What you should see

When it starts, the LEDs light up one at a time: red, blue, yellow, green. If one stays dark, check that LED's wiring (the long leg goes toward the pin).

```
Scanning the Qwiic port...
Found 0x39 - APDS9960 gesture sensor
Found 0x5a - MPR121 touch sensor
Playing a test tone
Ready. Touch the MPR121 pins or swipe over the gesture sensor.
Touched pad 0
  up/down 3, left/right -64, 9 readings, gain 4x
Swiped left
```

And a half second beep if the piezo is hooked up.

Each swipe or touch flashes its color: up or pad 0 = red, right or pad 1 = blue, down or pad 2 = yellow, left or pad 3 = green.

The "up/down, left/right" line shows how far the sensor thinks your hand moved. The bigger number decides the direction. Turn it off with `SHOW_SWIPE_NUMBERS` in `main.py`.

## If something's off

- Nothing found: push the Qwiic cables in all the way
- Only one found: swap the cables, one might be bad
- No swipes: keep your hand 5-15 cm above it and go a bit slower
- Swipes sometimes wrong: swipe all the way across in one smooth move
- Numbers show up but no swipe: if it says 0-2 readings your hand maxed out the sensor (the gain drops by itself, so try again a little higher). If both numbers are under 20, lower `MIN_MOVE` in `sketch.ino`
- Nothing shows up at all: hand's too fast or too far, or lower `HAND_START`
- Swipes wrong every time (like up always says right): change `TURN` in `sketch.ino` to 1, 2 or 3
- Want more range: lower `HAND_START` and `MIN_LIGHT` in `sketch.ino` (raise them if it picks up random swipes)
- Wrong pad number: don't touch anything while it starts up
- Pads go off by themselves: raise `TOUCH_LEVEL` and `RELEASE_LEVEL`. Missing touches: lower them
