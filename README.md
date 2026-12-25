# CogniAccelerant

A Simon-style memory game on the Arduino UNO Q. You repeat light and sound patterns with touch pads and hand swipes instead of buttons. It gets harder or easier depending on how you do, and it tracks your memory span and reaction time over time.

## How the code works

- `python/main.py` runs on the Linux side and makes the decisions
- `sketch/sketch.ino` runs on the STM32 chip and controls the LEDs and LED matrix
- they talk to each other with Bridge

## Tests

| Folder | What it tests |
| --- | --- |
| root (`python/`, `sketch/`) | week 1: the 4 LEDs and the LED matrix |
| `tests/week2-sensors` | touch + gesture sensors, piezo, LEDs flashing on each swipe/touch |
| `tests/week3-lcd` | the 16x2 LCD showing a score and trend arrow |
| `tests/all-parts` | everything at once, the LCD shows what the sensors pick up |
| `tests/direction-game` | an LED lights up, you swipe toward it or touch its pad, chirp if right, buzz if wrong |
| `tests/sequence-game` | **the newest version**: the memory game itself, the LEDs play a pattern and you repeat it. Saves every round and shows the score on the LCD |

Each folder has its own README with what you should see.

## Plans

- [Code plan](docs/code-plan.md): flowchart and pseudocode for the full game
- [Test plan](docs/test-plan.md): how I'm testing each part, what passed so far, and data tables

## All the pins

![Circuit diagram of the sequence game](docs/images/wiring.png)

| Part | Pin |
| --- | --- |
| Red LED | D2 |
| Blue LED | D3 |
| Yellow LED | D4 |
| Green LED | D5 |
| LCD RS | D7 |
| LCD E | D8 |
| Piezo | D9 and D10 (or D9 and GND, quieter) |
| LCD DB4-DB7 | D10-D13 |
| Gesture + touch sensors | Qwiic port |

The piezo and the LCD both want D10, so right now it's one or the other.

Each LED goes through a 180Ω resistor to GND. Full LCD wiring is in `tests/week3-lcd/README.md`.

## Week 1 test

To run it, make a new app in App Lab, paste in `python/main.py` and `sketch/sketch.ino`, and hit Run.

Each LED should light up for half a second (red, blue, yellow, green), then a bar on the LED matrix grows by one. The console prints which LED is on and the level.
