# Sequence game

Simon-style memory game. The 4 LEDs play a pattern, each with its own note, then you repeat it by swiping toward each LED in order (or touching pads 0-3). Every level adds one step and plays a bit faster. There's also a simpler direction game: set `GAME = "direction"` at the top of `python/main.py`.

## Hook-up

| Part | Pin |
| --- | --- |
| Red, blue, yellow, green LEDs | D2, D3, D4, D5 (each through a 180Ω resistor, short leg to GND) |
| Piezo / speaker | D9 and GND while the LCD is on. With `USE_LCD = false` in the sketch: D9 and D10 (about double the volume). Cone speaker: add a 100Ω resistor, or use a PAM8302 amp |
| Gesture + touch sensors | Qwiic port (UNO Q → APDS9960 → MPR121) |
| 16x2 LCD | RS D7, E D8, DB4-DB7 D10-D13, R/W to GND. Full table in `tests/week3-lcd/README.md` |

The LCD and the louder speaker hookup both need D10, so with the LCD plugged in the piezo moves to D9 and GND.

Put the LEDs in a + around the gesture sensor: red on the sensor's up side, blue right, yellow down, green left. Touch pads 0-3 answer red, blue, yellow, green.

## Libraries

- Adafruit APDS9960 Library
- Adafruit BusIO

The touch chip is set up by hand in the sketch, because the Adafruit MPR121 library can't read it on the UNO Q.

## How it plays

1. The LEDs light up one at a time as a wiring check.
2. Warm-up: each LED lights up and you swipe toward it once, so it tunes to how you swipe that day.
3. Game: all 4 LEDs blink, the pattern plays, a laser zip means go. Every swipe lights the LED it was read as, with its note.

To swipe, start on the far side of the sensor from the LED and sweep across it toward the LED, about 5-10 cm up. For a second after each swipe it ignores your hand heading back into position.

Sounds: power-up = new game, laser zip = go, arpeggio = level done, fanfare = new best, sad slide + falling notes = game over, bip-bip = didn't catch that (no penalty).

## Saved scores

Every round gets saved, and the LCD shows your score. Turn saving off with `SAVE_ROUNDS = False` at the top of `python/main.py`.

The files go in a `data` folder next to the `python` folder (or `cogniaccelerant-data` in the home folder if that doesn't work). The console prints where at startup.

- `rounds.csv`: one line per round. The level, the pattern, passed / wrong / too slow, how many steps you got, swipe or pad for each step, and how long each step took
- `sessions.csv`: one line per game. Score, high score, number of rounds, average time per step, how many swipes vs pads

Score is your memory span: the longest pattern you got all the way right (0 if you miss the first one). The files stay after you turn it off, so the high score and trend keep counting your old games.

What the LCD shows:

1. "starting up..." then "Warm up: swipe each LED"
2. New game: your high score
3. Each level: `Level 3    Hi:6` with "Watch..." while the pattern plays, then "Your turn!"
4. Level done: your average time per step, or "NEW HIGH SCORE!"
5. Game over: `Score:5   Hi:6` and the trend arrow (your last 3 games vs the 3 before, same as the week 3 LCD test)

## How the swipe reading works

- The sketch learns the background light each light sensor sees with no hand, and takes it off every reading. Without that, at higher gain the sensor thought a hand never left.
- It compares where the hand was over the 4 light sensors at the start of the swipe vs the end (first third vs last third, so fast swipes still work). Readings where a sensor is maxed out are skipped.
- The gain turns itself down when a hand maxes the sensor and up when it's faint. Swipes that are too faint or too small get asked again instead of guessed.
- Python turns the movement into an angle. The sensor's directions aren't evenly spaced (red and green are only about 60° apart), so each LED has its own angle and its own spread, learned from your right answers. A swipe is scored in "spreads" from each LED.

## Tuning

Everything is a constant at the top of `sketch.ino` and `main.py`:

- `MIN_MOVE`, `MIN_BRIGHT`: how much movement / brightness a swipe needs
- `START_ANGLES`, `START_SPREADS`: where each LED's swipes usually land
- `SURE_SCORE`, `MAX_SCORE`: how sure it has to be before it picks an LED
- `REPOSITION_TIME`: how long it ignores your hand coming back
- `TONE_TEST = True` plays 8 pitches at startup to find the speaker's loudest one (this piezo: 4500 Hz)
