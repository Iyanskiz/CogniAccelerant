# CogniAccelerant - week 2 sensor test
# 1. Scans the Qwiic port so you can see both sensors were found.
# 2. Plays a test tone on the piezo.
# 3. Prints every pad touch and every swipe.

from arduino.app_utils import *
import time

SENSORS = {0x39: "APDS9960 gesture sensor", 0x5A: "MPR121 touch sensor"}
started = False

# The sensor names directions from its own point of view, and ours is
# turned around compared to the player, so every direction gets flipped here.
# If the sensor gets mounted a different way later, change these words.
FIX_DIRECTION = {"up": "down", "down": "up", "left": "right", "right": "left"}


# The sketch calls these three whenever something happens
def on_i2c_found(addr):
    print("Found", hex(addr), "-", SENSORS.get(addr, "something else"))


def on_touched(pad):
    print("Touched pad", pad)


def on_swiped(direction):
    print("Swiped", FIX_DIRECTION[direction])


Bridge.provide("i2c_found", on_i2c_found)
Bridge.provide("touched", on_touched)
Bridge.provide("swiped", on_swiped)


def loop():
    global started

    # Run the scan and the tone once, right after the app starts
    if not started:
        print("Scanning the Qwiic port...")
        Bridge.call("scan_i2c")
        print("Playing a test tone")
        Bridge.call("beep", 440, 500)
        print("Ready. Touch the MPR121 pins or swipe over the gesture sensor.")
        started = True

    time.sleep(0.1)


App.run(user_loop=loop)
