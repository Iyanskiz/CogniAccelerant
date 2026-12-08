# direction game: an led lights up, swipe toward it over the gesture sensor
# (or touch the matching pad 0-3). the speaker plays a happy chirp if you're
# right and a low buzz if you're wrong or too slow.
#
# put the 4 leds in a + around the gesture sensor. at the start it lights each
# one and you swipe toward it twice, so it learns which way each led is.
# that way the sensor always matches the leds, however everything is turned

from arduino.app_utils import *
import queue
import random
import time

SENSORS = {0x39: "APDS9960 gesture sensor", 0x5A: "MPR121 touch sensor"}
DIRECTIONS = ["up", "right", "down", "left"]
COLORS = ["red", "blue", "yellow", "green"]

# sound numbers the sketch knows
RIGHT, WRONG, TRY_AGAIN, GO = 0, 1, 2, 3

TIME_LIMIT = 6.0     # seconds to answer before it counts as wrong
PAUSE = 1.2          # seconds between rounds

found = []
answers = queue.Queue()   # the sensor callbacks drop answers here, the game loop picks them up
started = False

# sensor direction -> led, filled in by the calibration
swipe_to_led = {}

target = None
round_start = 0
next_round_at = 0
score = 0
rounds = 0


def on_i2c_found(addr):
    found.append(addr)
    print("Found", hex(addr), "-", SENSORS.get(addr, "something else"))


def on_touched(pad):
    print("Touched pad", pad)
    if pad < 4:
        answers.put(("pad", pad))


def on_swiped(direction):
    print("Sensor saw", direction)
    answers.put(("swipe", DIRECTIONS.index(direction)))


def on_swipe_missed(reason):
    print("Missed swipe:", reason)
    answers.put(("missed", None))


# prints for every swipe, even missed ones, so you can see what the sensor saw
def on_swipe_info(move_ud, move_lr, readings, gain, brightest):
    print(f"  up/down {move_ud}, left/right {move_lr}, {readings} readings, gain {gain}x, brightest {brightest}")


Bridge.provide("i2c_found", on_i2c_found)
Bridge.provide("touched", on_touched)
Bridge.provide("swiped", on_swiped)
Bridge.provide("swipe_missed", on_swipe_missed)
Bridge.provide("swipe_info", on_swipe_info)


def clear_answers():
    while not answers.empty():
        answers.get()


# lights each led and waits for 2 swipes toward it that agree,
# so one misread swipe can't mess up the whole game
def calibrate():
    print("\nCalibration: swipe TOWARD each led as it lights up, twice each")
    taken = {}
    led = 0
    first = None   # the first of the 2 swipes for this led
    while led < 4:
        clear_answers()
        Bridge.call("show_target", led)
        Bridge.call("play_sound", GO)
        print(f"  swipe toward the {COLORS[led]} led")
        kind, value = answers.get()
        if kind != "swipe":
            if kind == "missed":
                Bridge.call("play_sound", TRY_AGAIN)
            continue
        if value in taken:
            # two leds can't share a direction, so that swipe went the wrong way
            print(f"  that's the same way as the {COLORS[taken[value]]} led, try again")
            Bridge.call("play_sound", WRONG)
            first = None
            continue
        if first is None:
            first = value
            print("  got it, once more")
            continue
        if value != first:
            print("  those 2 swipes didn't match, try again")
            Bridge.call("play_sound", WRONG)
            first = None
            continue
        taken[value] = led
        Bridge.call("play_sound", RIGHT)
        first = None
        led += 1
    Bridge.call("show_target", -1)
    swipe_to_led.update(taken)
    print("Calibrated:", ", ".join(f"{COLORS[l]} = sensor {DIRECTIONS[d]}" for d, l in sorted(taken.items())))


def new_round():
    global target, round_start
    clear_answers()
    Bridge.call("gesture_peek")   # start counting fresh for this round
    target = random.randrange(4)
    Bridge.call("show_target", target)
    Bridge.call("play_sound", GO)
    round_start = time.time()
    print(f"\nGo {COLORS[target]}!")


def end_round(correct, why):
    global target, next_round_at, score, rounds
    Bridge.call("show_target", -1)
    Bridge.call("play_sound", RIGHT if correct else WRONG)
    rounds += 1
    if correct:
        score += 1
    print(f"{why} - score {score}/{rounds}")
    target = None
    next_round_at = time.time() + PAUSE


def loop():
    global started, next_round_at

    if not started:
        print("Scanning the Qwiic port...")
        Bridge.call("scan_i2c")
        for addr, name in SENSORS.items():
            if addr not in found:
                print("MISSING:", name, "- check the Qwiic cable")
        print("Sensors:", Bridge.call("sensor_status"))
        print("Touch chip:", Bridge.call("touch_check"))
        calibrate()
        print("\nGame on! Swipe toward the led that lights up, or touch its pad")
        started = True
        next_round_at = time.time() + 1

    if target is None:
        if time.time() >= next_round_at:
            new_round()
        time.sleep(0.05)
        return

    try:
        kind, value = answers.get(timeout=0.05)
    except queue.Empty:
        if time.time() - round_start > TIME_LIMIT:
            # shows whether the sensor noticed a hand at all this round
            print("  sensor during this round:", Bridge.call("gesture_peek"))
            end_round(False, "Too slow")
        return

    if kind == "missed":
        # the sensor didn't catch it, so let them try again without losing a point
        Bridge.call("play_sound", TRY_AGAIN)
        return

    led = swipe_to_led[value] if kind == "swipe" else value
    if kind == "swipe":
        Bridge.call("flash_led", led)
    took = time.time() - round_start
    if led == target:
        end_round(True, f"Right! {took:.2f}s")
    else:
        end_round(False, f"Wrong, you went {COLORS[led]}")


App.run(user_loop=loop)
