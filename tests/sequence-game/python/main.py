# cogniaccelerant games, with the 4 leds in a + around the gesture sensor:
#
#   sequence (simon): the leds play a pattern with a note each, then you repeat it
#   by swiping toward each led in order (or touching pads 0-3). every round adds
#   one more step and plays it a bit faster
#
#   direction: one led lights up, swipe toward it as fast as you can
#
# to swipe, start past the sensor on the far side from the led and sweep across it
# toward the led, about 5-10 cm up. for a moment after each swipe it ignores your
# hand heading back into position, so you don't have to lift it out of the way

from arduino.app_utils import *
import math
import queue
import random
import time

GAME = "sequence"    # "sequence" or "direction"

SENSORS = {0x39: "APDS9960 gesture sensor", 0x5A: "MPR121 touch sensor"}
COLORS = ["red", "blue", "yellow", "green"]

# which way the sensor reads a swipe toward each led, and how much your swipes for
# that led wander. from your real swipes in testing:
#   red 177-236 (wanders the most), blue 69-125, yellow 0-51, green 258-299
# red and green are only about 60 deg apart, and so are yellow and blue, so just
# picking the closest one got the wobbly red swipes wrong. now each led also
# knows its own spread: a swipe 25 deg from red is normal, 25 deg from green isn't
START_ANGLES = {0: 210.0, 1: 95.0, 2: 20.0, 3: 275.0}
START_SPREADS = {0: 22.0, 1: 18.0, 2: 16.0, 3: 14.0}
led_angles = dict(START_ANGLES)
led_spreads = dict(START_SPREADS)

# sound numbers the sketch knows
RIGHT, WRONG, TRY_AGAIN, GO, LEVEL_UP, GAME_OVER, NEW_GAME, NEW_BEST = range(8)

SURE_SCORE = 0.5     # the best led has to be this many spreads closer than the next, or it's a tie
MAX_SCORE = 3.5      # further than this many spreads from every led and it doesn't count at all
MIN_SPREAD, MAX_SPREAD = 10.0, 35.0
WARM_UP_ANGLE = 55   # a warm up swipe has to be this close to where that led normally is
LEARN_RATE = 0.2     # how much each right answer fine tunes that led's angle and spread
SHOW_MS = 60         # how long the led you swiped toward lights up (with its note). short,
                     # because the sensor can't read your next swipe while it plays
REPOSITION_TIME = 1.0   # how long after a swipe your hand might still be getting back into place
REPOSITION_ANGLE = 90   # ...and heading back at least this far round from the last swipe

# direction game
TIME_LIMIT = 5.0     # seconds to answer before it counts as wrong
PAUSE = 0.7          # seconds between rounds

# sequence game
START_LENGTH = 2
STEP_TIME = 4.0      # seconds you get for each step before it counts as wrong

found = []
answers = queue.Queue()   # the sensor callbacks drop answers here, the game loop picks them up
started = False
last_swipe_time = 0
last_swipe_angle = 0

score = 0
rounds = 0
best_level = 0


def angle_of(ud, lr):
    return math.degrees(math.atan2(lr, ud)) % 360


def angle_gap(a, b):
    return abs((a - b + 180) % 360 - 180)


def average_angle(a, b, weight_b=0.5):
    # averages on a circle, so 350 and 10 give 0 instead of 180
    x = (1 - weight_b) * math.cos(math.radians(a)) + weight_b * math.cos(math.radians(b))
    y = (1 - weight_b) * math.sin(math.radians(a)) + weight_b * math.sin(math.radians(b))
    return math.degrees(math.atan2(y, x)) % 360


def on_i2c_found(addr):
    found.append(addr)
    print("Found", hex(addr), "-", SENSORS.get(addr, "something else"))


def on_touched(pad):
    print("  touched pad", pad)
    if pad < 4:
        answers.put(("pad", pad))


def on_swiped(move_ud, move_lr, readings, gain, brightest):
    angle = angle_of(move_ud, move_lr)
    print(f"  swipe at {angle:.0f} deg (up/down {move_ud}, left/right {move_lr}, {readings} readings, gain {gain}x, brightest {brightest})")
    answers.put(("swipe", (angle, time.time())))


def on_swipe_missed(reason, move_ud, move_lr, readings, gain, brightest):
    print(f"  missed swipe: {reason} (up/down {move_ud}, left/right {move_lr}, {readings} readings, gain {gain}x, brightest {brightest})")
    answers.put(("missed", (None, time.time())))


Bridge.provide("i2c_found", on_i2c_found)
Bridge.provide("touched", on_touched)
Bridge.provide("swiped", on_swiped)
Bridge.provide("swipe_missed", on_swipe_missed)


def clear_answers():
    while not answers.empty():
        answers.get()


# how far a swipe is from each led, counted in that led's own spreads, best first
def led_scores(angle):
    return sorted((angle_gap(angle, led_angles[led]) / led_spreads[led], led) for led in led_angles)


# which led a swipe is, or None if it's a tie or nowhere near any of them.
# on a tie, if the led it's waiting for is one of the two, you get the benefit of the doubt
def closest_led(angle, expected=None):
    scores = led_scores(angle)
    (best, led), (second, runner_up) = scores[0], scores[1]
    if best > MAX_SCORE:
        return None
    if second - best < SURE_SCORE:
        return expected if expected in (led, runner_up) else None
    return led


# between two swipes your hand has to get back into position, and when it passes
# over the sensor on the way that reads as a swipe too (that's what broke "red red"
# and "blue red blue" in testing). so for a moment after each swipe, a swipe that
# heads back the other way and isn't the one it's waiting for gets ignored
def is_repositioning(angle, at, expected):
    if at - last_swipe_time > REPOSITION_TIME:
        return False
    if angle_gap(angle, last_swipe_angle) < REPOSITION_ANGLE:
        return False
    return expected is None or closest_led(angle) != expected


# waits for the next answer and turns it into an led number.
# gives back None if time ran out. missed or unclear swipes just play the
# try again blips and keep waiting, they don't count as wrong
def wait_for_led(timeout, expected=None):
    global last_swipe_time, last_swipe_angle
    give_up_at = time.time() + timeout
    while True:
        left = give_up_at - time.time()
        if left <= 0:
            return None, None
        try:
            kind, value = answers.get(timeout=left)
        except queue.Empty:
            return None, None
        if kind == "pad":
            return value, None
        angle, at = value
        if kind == "missed":
            # a miss while your hand is getting back into position doesn't need the blips
            if at - last_swipe_time > REPOSITION_TIME:
                Bridge.call("play_sound", TRY_AGAIN)
            continue
        if is_repositioning(angle, at, expected):
            print("  (your hand getting back into position, skipped)")
            continue
        led = closest_led(angle, expected)
        if led is None:
            print("  couldn't tell which led, try again")
            Bridge.call("play_sound", TRY_AGAIN)
            continue
        last_swipe_time = at
        last_swipe_angle = angle
        print(f"  read as {COLORS[led]}")
        show_swipe(led)
        return led, angle


# nudge that led's angle and spread toward how you actually swipe, so it keeps getting better
def learn(led, angle):
    if angle is None:
        return
    gap = angle_gap(angle, led_angles[led])
    spread = math.sqrt((1 - LEARN_RATE) * led_spreads[led] ** 2 + LEARN_RATE * gap ** 2)
    led_spreads[led] = min(MAX_SPREAD, max(MIN_SPREAD, spread))
    led_angles[led] = average_angle(led_angles[led], angle, LEARN_RATE)


# one swipe toward each led so it fine tunes to how you swipe today. last time a
# junk swipe got learned for blue and then every blue swipe read as red, so now a
# warm up swipe only counts if it's somewhere near where that led normally is
def warm_up():
    print("\nWarm up: swipe toward each led as it lights up")
    led = 0
    while led < 4:
        clear_answers()
        Bridge.call("show_target", led)
        Bridge.call("play_sound", GO)
        print(f"  swipe toward {COLORS[led]}")
        kind, value = answers.get()
        if kind == "missed":
            Bridge.call("play_sound", TRY_AGAIN)
            continue
        if kind != "swipe":
            continue
        angle = value[0]
        if angle_gap(angle, START_ANGLES[led]) > WARM_UP_ANGLE:
            seen = closest_led(angle)
            if seen is not None:
                show_swipe(seen)
            print(f"  that read as {COLORS[seen] if seen is not None else 'in between'}, once more")
            Bridge.call("play_sound", WRONG)
            continue
        led_angles[led] = average_angle(START_ANGLES[led], angle)
        Bridge.call("show_target", -1)
        show_swipe(led)
        led += 1
    print("Tuned:", ", ".join(f"{COLORS[l]} {a:.0f} deg" for l, a in sorted(led_angles.items())))
    Bridge.call("play_sound", RIGHT)
    time.sleep(1)


# lights the led the swipe was read as, with its note, so you always see what it thought
def show_swipe(led):
    Bridge.call("play_note", led, SHOW_MS)


# ---------- direction game ----------

def direction_round():
    global score, rounds
    clear_answers()
    Bridge.call("gesture_peek")   # start counting fresh for this round
    target = random.randrange(4)
    Bridge.call("show_target", target)
    Bridge.call("play_sound", GO)
    start = time.time()
    print(f"\nGo {COLORS[target]}!")

    led, angle = wait_for_led(TIME_LIMIT, target)
    Bridge.call("show_target", -1)
    rounds += 1
    if led is None:
        print("  sensor during this round:", Bridge.call("gesture_peek"))
        Bridge.call("play_sound", WRONG)
        print(f"Too slow - score {score}/{rounds}")
    elif led == target:
        learn(led, angle)
        score += 1
        Bridge.call("play_sound", RIGHT)
        print(f"Right! {time.time() - start:.2f}s - score {score}/{rounds}")
    else:
        Bridge.call("play_sound", WRONG)
        print(f"Wrong, you went {COLORS[led]} - score {score}/{rounds}")
    time.sleep(PAUSE)


# ---------- sequence game ----------

sequence = []


def play_sequence():
    # starts slow and speeds up as the sequence gets longer
    note_ms = max(250, 650 - 40 * len(sequence))
    gap = max(0.2, note_ms * 0.6 / 1000)
    for led in sequence:
        Bridge.call("play_note", led, note_ms)
        time.sleep(gap)


# all 4 leds blink, so it's clear a new pattern is about to play
def get_ready(blinks):
    for _ in range(blinks):
        Bridge.call("show_all", 1)
        time.sleep(0.15)
        Bridge.call("show_all", 0)
        time.sleep(0.15)
    time.sleep(0.6)


def sequence_round():
    global best_level, sequence
    if not sequence:
        sequence = [random.randrange(4) for _ in range(START_LENGTH)]
        print("\nNew game! Watch the leds, then swipe toward them in the same order")
        Bridge.call("play_sound", NEW_GAME)
        get_ready(3)
    else:
        get_ready(1)

    level = len(sequence)
    print(f"\nLevel {level}: " + " ".join(COLORS[l] for l in sequence))
    play_sequence()
    clear_answers()
    Bridge.call("play_sound", GO)

    times = []
    step_start = time.time()
    for step, want in enumerate(sequence):
        # extra time for the first step so you can get your hand ready
        led, angle = wait_for_led(STEP_TIME + (2 if step == 0 else 0), want)
        if led is None:
            print(f"  too slow on step {step + 1}")
            game_over(level, want)
            return
        if led != want:
            print(f"  step {step + 1}: you went {COLORS[led]}, it was {COLORS[want]}")
            game_over(level, want)
            return
        learn(led, angle)
        times.append(time.time() - step_start)
        step_start = time.time()

    new_best = level > best_level
    best_level = max(best_level, level)
    print(f"Got all {level}! avg {sum(times) / len(times):.2f}s per step, best level {best_level}"
          + (" - NEW BEST!" if new_best else ""))
    Bridge.call("play_sound", NEW_BEST if new_best else LEVEL_UP)
    sequence.append(random.randrange(4))
    time.sleep(0.8)


def game_over(level, want):
    global sequence
    Bridge.call("play_sound", WRONG)
    time.sleep(0.3)
    # blinks the one it should have been 3 times
    for _ in range(3):
        Bridge.call("play_note", want, 150)
        time.sleep(0.15)
    time.sleep(0.3)
    Bridge.call("play_sound", GAME_OVER)
    reached = level - 1
    print(f"Game over - you got through level {reached}, best ever {max(best_level, reached)}")
    sequence = []
    time.sleep(1.5)


# every piezo has one pitch where it's way louder than the rest. this plays 8 pitches
# with all 4 leds counting them off, so you can hear which number is loudest
TONE_TEST = False    # 4500 Hz (the highest one) came out loudest, so the sounds are tuned up there
TEST_PITCHES = [1500, 2000, 2500, 2800, 3100, 3500, 4000, 4500]


def tone_test():
    print("\nLoudness test: listen for which number is the loudest")
    time.sleep(1)
    for number, freq in enumerate(TEST_PITCHES, 1):
        print(f"  {number}: {freq} Hz")
        Bridge.call("show_all", 1)
        Bridge.call("beep", freq, 500)
        Bridge.call("show_all", 0)
        time.sleep(0.6)
    print("Tell me the number that was loudest\n")


def loop():
    global started

    if not started:
        if TONE_TEST:
            tone_test()
        print("Scanning the Qwiic port...")
        Bridge.call("scan_i2c")
        for addr, name in SENSORS.items():
            if addr not in found:
                print("MISSING:", name, "- check the Qwiic cable")
        print("Sensors:", Bridge.call("sensor_status"))
        print("Touch chip:", Bridge.call("touch_check"))
        warm_up()
        started = True

    if GAME == "sequence":
        sequence_round()
    else:
        direction_round()


App.run(user_loop=loop)
