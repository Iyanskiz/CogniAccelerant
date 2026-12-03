# week 2 test: find both sensors, beep once, then print every touch and swipe

from arduino.app_utils import *
import time

SENSORS = {0x39: "APDS9960 gesture sensor", 0x5A: "MPR121 touch sensor"}
started = False

# only change this if a direction is wrong EVERY time
# like if left always shows right, do "left": "right", "right": "left"
FIX_DIRECTION = {"up": "up", "down": "down", "left": "left", "right": "right"}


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

    # only do the scan and beep once at the start
    if not started:
        print("Scanning the Qwiic port...")
        Bridge.call("scan_i2c")
        print("Playing a test tone")
        Bridge.call("beep", 440, 500)
        print("Ready. Touch the MPR121 pins or swipe over the gesture sensor.")
        started = True

    time.sleep(0.1)


App.run(user_loop=loop)
