# CogniAccelerant

A Simon-style memory game on the Arduino UNO Q. You repeat light and sound patterns with touch pads and hand swipes instead of buttons. It gets harder or easier depending on how you do, and it tracks your memory span and reaction time over time.

## How the code works

- `python/main.py` runs on the Linux side and makes the decisions
- `sketch/sketch.ino` runs on the STM32 chip and controls the LEDs and LED matrix
- they talk to each other with Bridge

## Week 1 test

Wiring on the breadboard:

| LED | Pin |
| --- | --- |
| Red | D2 |
| Blue | D3 |
| Yellow | D4 |
| Green | D5 |

Each LED goes through a resistor to GND.

To run it, make a new app in App Lab, paste in `python/main.py` and `sketch/sketch.ino`, and hit Run.

Each LED should light up for half a second (red, blue, yellow, green), then a bar on the LED matrix grows by one. The console prints which LED is on and the level.
