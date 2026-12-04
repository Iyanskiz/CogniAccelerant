# Week 2: sensor test

Makes sure both sensors and the piezo work before the game uses them.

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

```
Scanning the Qwiic port...
Found 0x39 - APDS9960 gesture sensor
Found 0x5a - MPR121 touch sensor
Playing a test tone
Ready. Touch the MPR121 pins or swipe over the gesture sensor.
Touched pad 0
Swiped left
```

And a half second beep if the piezo is hooked up.

If the LEDs are hooked up, each swipe or touch flashes its color: up or pad 0 = red, right or pad 1 = blue, down or pad 2 = yellow, left or pad 3 = green.

## If something's off

- Nothing found: push the Qwiic cables in all the way
- Only one found: swap the cables, one might be bad
- No swipes: keep your hand 5-15 cm above it and go a bit slower
- Swipes sometimes wrong: swipe all the way across in one smooth move
- Swipes wrong every time: swap the words in `FIX_DIRECTION` in `main.py`
- Want more range: lower `HAND_START` and `MIN_LIGHT` in `sketch.ino` (raise them if it picks up random swipes)
- Wrong pad number: don't touch anything while it starts up
- Pads go off by themselves: raise `TOUCH_LEVEL` and `RELEASE_LEVEL`. Missing touches: lower them
