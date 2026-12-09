# Code plan

How the full memory game is going to work, before I write it. This builds on the direction game in `tests/direction-game`, which already does the LEDs, sounds, calibration and reading touches and swipes.

## Who does what

```mermaid
flowchart LR
  subgraph L["Linux side: python/main.py"]
    G["Game logic<br>pattern, scoring, difficulty"]
    S["Save every round<br>and every session"]
  end
  subgraph M["STM32 side: sketch.ino"]
    IN["Touch pads + gesture sensor"]
    OUT["4 LEDs, piezo, LCD"]
  end
  IN -- touch / swipe --> G
  G -- light this LED, play this sound --> OUT
  G --> S
  S --> D["Dashboard with graphs"]
```

The Python side makes all the decisions. The sketch just reads the sensors and drives the LEDs, speaker and LCD. They talk over Bridge.

## Flowchart

```mermaid
flowchart TD
  A["Power on"] --> B["Find both sensors, flash each LED once"]
  B --> C["Calibrate: swipe toward each LED twice"]
  C --> D["Start: length = 2, normal speed, streak = 0"]
  D --> E["Make a random pattern that's length colors long"]
  E --> F["Play it: each color lights its LED and beeps"]
  F --> G["Wait for the next answer, up to 6 s"]
  G -- touch or swipe --> H{"Right color?"}
  G -- too slow --> L
  H -- yes --> I["Save the reaction time"]
  I --> J{"Whole pattern done?"}
  J -- no --> G
  J -- yes --> K["Chirp, streak + 1<br>2 in a row: length + 1<br>past 6: play faster"]
  H -- no --> L["Buzz, length - 1 but never below 2<br>streak = 0"]
  K --> M["Log the round"]
  L --> M
  M --> N{"10 rounds done?"}
  N -- no --> E
  N -- yes --> O["Work out memory span, accuracy<br>and average reaction time"]
  O --> P["Show the score and an up or down arrow on the LCD"]
  P --> Q["Save the session for the dashboard"]
```

## Pseudocode

```
calibrate()
length = 2, streak = 0, speed = normal

repeat 10 rounds:
    pattern = random colors, length long
    play pattern (LED + beep each, gap depends on speed)

    for each color in pattern:
        wait for touch or swipe, up to 6 s
        if too slow or wrong color: round failed, stop
        save how long the answer took

    if round passed:
        chirp, streak += 1
        if streak == 2: length += 1, streak = 0
        if length > 6: speed = faster
    else:
        buzz, length = max(2, length - 1), streak = 0

    log: length, passed or failed, touch or swipe, reaction times

memory span = longest pattern I got right
accuracy = rounds passed / 10
reaction = average of all answer times
trend = average of the last 3 sessions vs the 3 before
show score + trend arrow on the LCD, save the session
```

## Things to watch out for

- **Pin clash:** the louder speaker hookup uses D9 and D10, but D10 is also LCD DB4. If I go back to the LCD, either the speaker goes back to just D9 or the LCD moves. A Qwiic OLED would skip this, since it plugs into the Qwiic chain and uses no pins.
- Missed swipes (two blips) don't count as wrong, same as the direction game, so the sensor missing my hand doesn't lower my score.
