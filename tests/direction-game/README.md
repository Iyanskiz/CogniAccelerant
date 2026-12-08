# Direction game

An LED lights up, you swipe toward it over the gesture sensor (or touch its pad), and the speaker plays a chirp if you're right or a buzz if you're wrong or too slow. No LCD.

## Hook-up

| Part | Pin |
| --- | --- |
| Red, blue, yellow, green LEDs | D2, D3, D4, D5 (each through a 180Ω resistor, short leg to GND) |
| Piezo / speaker | D9 and GND, or D9 and D10 for about double the volume (cone speaker: add a 100Ω resistor) |
| Gesture + touch sensors | Qwiic port (UNO Q → APDS9960 → MPR121) |

Put the 4 LEDs in a + around the gesture sensor. Touch pads 0-3 answer red, blue, yellow, green.

## Libraries

Add in App Lab before running:

- Adafruit APDS9960 Library
- Adafruit BusIO

(The touch chip is set up by hand in the sketch, because the Adafruit MPR121 library can't read it on the UNO Q.)

## How it plays

1. The LEDs light up one at a time as a wiring check.
2. Calibration: each LED lights up and you swipe toward it twice. It learns which way each LED is, so it doesn't matter how the sensor is turned.
3. Game: an LED lights up, you have 6 seconds to swipe toward it or touch its pad.

Sounds: short tick = go, rising chirp = right, buzz = wrong or too slow, two blips = it didn't catch the swipe (no point lost).

## If something's off

- "Missed swipe: too close": swipe 5-10 cm above the sensor
- "Missed swipe: went diagonal": swipe straight toward the LED, all the way past the sensor
- Rounds keep timing out: the console prints what the sensor saw that round. If it's almost nothing, get closer or lower `HAND_START`
- Pads go off by themselves: raise `TOUCH_LEVEL` and `RELEASE_LEVEL`. Missing touches: lower them
