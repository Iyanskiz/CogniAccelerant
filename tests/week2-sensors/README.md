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
- No swipes: move your hand about 5 to 10 cm above the sensor, a bit slower.
