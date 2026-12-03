# Week 2: sensor test

Checks that both sensors and the piezo work before any game code uses them.

## Hook-up

1. Solder the header pins onto the MPR121.
2. Chain the Qwiic cables: UNO Q Qwiic port → APDS9960 → MPR121.
3. Piezo: one leg to D9, the other to GND.

## Libraries

In App Lab, add these two libraries to the sketch before running:

- Adafruit MPR121
- Adafruit APDS9960 Library

## What you should see in the console

```
Scanning the Qwiic port...
Found 0x39 - APDS9960 gesture sensor
Found 0x5a - MPR121 touch sensor
Playing a test tone
Ready. Touch the MPR121 pins or swipe over the gesture sensor.
Touched pad 0
Swiped left
```

You should also hear a half-second beep.

## If something's missing

- Nothing found: check the Qwiic cables are clicked all the way in.
- Only one address found: swap the two cables to see if one is bad.
- No swipes: move your hand about 5 to 15 cm above the sensor, a bit slower.
- Want more range: lower `HAND_START` and `MIN_LIGHT` in `sketch.ino`. Swipes from too far or random swipes on their own: raise them.

## If it says the wrong thing

- Wrong swipe direction every time: the sensor is just turned a different way than you. Swap the words in `FIX_DIRECTION` at the top of `main.py`. Only do this if it's wrong every single time, not just sometimes.
- Swipes sometimes wrong: swipe all the way across in one smooth move, starting and ending past the edges of the sensor. The sketch compares where your hand came in with where it left, so a full swipe reads best. If small wiggles count as swipes, raise `MIN_MOVE` in `sketch.ino`; if real swipes get missed, lower it.
- Wrong pad number: don't touch any pads while the app starts (that's when it learns "not touched"). Bare holes sit close together, so it reports whichever pad your finger presses hardest. Proper copper pads spaced apart fix this for good.
- Pads trigger by themselves: raise `TOUCH_LEVEL` and `RELEASE_LEVEL` in `sketch.ino`. Missed touches: lower them.
