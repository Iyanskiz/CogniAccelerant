# all parts test: everything hooked up at once, the lcd shows what the sensors see

from arduino.app_utils import *
import time

SENSORS = {0x39: "APDS9960 gesture sensor", 0x5A: "MPR121 touch sensor"}
found = []
started = False


def on_i2c_found(addr):
    found.append(addr)
    print("Found", hex(addr), "-", SENSORS.get(addr, "something else"))


def on_touched(pad):
    print("Touched pad", pad)


def on_swiped(direction):
    print("Swiped", direction)


# prints for every swipe, even missed ones, so you can see what the sensor saw
def on_swipe_info(move_ud, move_lr, readings, gain):
    print(f"  up/down {move_ud}, left/right {move_lr}, {readings} readings, gain {gain}x")


Bridge.provide("i2c_found", on_i2c_found)
Bridge.provide("touched", on_touched)
Bridge.provide("swiped", on_swiped)
Bridge.provide("swipe_info", on_swipe_info)


def loop():
    global started

    # only do the scan and beep once at the start
    if not started:
        print("Scanning the Qwiic port...")
        Bridge.call("scan_i2c")
        print("Playing a test tone")
        Bridge.call("beep", 440, 500)
        Bridge.call("lcd_show", f"Found {len(found)} sensors", "Swipe or touch!")
        print("Ready. Touch the pads or swipe over the gesture sensor.")
        started = True

    time.sleep(0.1)


App.run(user_loop=loop)
