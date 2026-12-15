# Test plan

How I'm checking each part works before putting the whole game together. Each part gets tested on its own first (the `tests/` folders), then together in the direction game, then in the full game.

## Part tests

| Part | Test | Pass if | Status |
| --- | --- | --- | --- |
| Board | Plug in, open App Lab, run an app | App runs | Passed 12/7 |
| Sensors on Qwiic | Run the I2C scan | Finds 0x39 (gesture) and 0x5A (touch) | Passed 12/3 |
| LEDs | Startup check lights each one | All 4 light in order (red, blue, yellow, green) | Passed 12/7 |
| Piezo | Play the beep | You can hear it | Passed 12/3 |
| Touch pads | Touch each pad 20 times | 19 of 20 or better, no touches by themselves | Redo with the 12/8 touch code |
| Gesture sensor | Swipe 20 times in each direction (table below) | 90% or better each way | Not done yet |
| LCD | Power it with no code, contrast pin to GND | Top row shows solid boxes | Failed 12/7, blank. Check 5V reaches pin 2, or switch to an OLED |
| Direction game | Play 20 rounds | Right answers get a chirp, wrong or slow get a buzz | Retest after the 12/8 fixes |

## Full game tests (once it's built)

| Test | Pass if |
| --- | --- |
| Length goes up after 2 right in a row | Watch the console while playing |
| Length goes down after a miss, never below 2 | Miss on purpose a few times |
| Speeds up past length 6 | Gap between colors gets shorter |
| Reaction times are right | Film in slow-mo, compare to what it saved, within 50 ms |
| LCD trend arrow | Fake scores going up show up, going down show down |
| Real people | 3-5 people play 3 times each, every session gets saved |

## Swipe accuracy data

Swipe 5-10 cm above the sensor, straight toward each LED. Missed = two blips (it didn't catch it).

| Toward | Tries | Right | Wrong | Missed | Accuracy |
| --- | --- | --- | --- | --- | --- |
| Red | 20 | | | | |
| Blue | 20 | | | | |
| Yellow | 20 | | | | |
| Green | 20 | | | | |

The console prints the numbers behind every swipe (`swipe_info`), so I'll save those too and graph how far each swipe moved.

## Swipe angles so far

These are the angles the sensor read for each LED while I was fixing the sequence game. I didn't count the swipes, so this shows where they land, not how accurate it is.

| Toward | Lowest | Highest | Starting angle in the code |
| --- | --- | --- | --- |
| Yellow | 0° | 51° | 20° |
| Blue | 69° | 125° | 95° |
| Red | 177° | 236° | 210° |
| Green | 258° | 299° | 275° |

![Chart of the swipe angles for each LED](images/swipe-angles.png)

The tightest gaps are yellow to blue (18°) and red to green (22°), so those are the mix-ups to look for in the 20 swipe test.

## Touch pad data

| Pad | Tries | Caught | Missed | Went off by itself |
| --- | --- | --- | --- | --- |
| 0 (red) | 20 | | | |
| 1 (blue) | 20 | | | |
| 2 (yellow) | 20 | | | |
| 3 (green) | 20 | | | |
