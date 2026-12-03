# week 1 test: flash each led, then grow a bar on the led matrix
# if this works, python and the sketch are talking

from arduino.app_utils import *
import time

COLORS = ["red", "blue", "yellow", "green"]  # pins D2-D5
level = 1


def loop():
    global level

    for i, color in enumerate(COLORS):
        print("Lighting", color)
        Bridge.call("set_led", i, True)
        time.sleep(0.5)
        Bridge.call("set_led", i, False)

    # matrix is 13 wide so loop back to 1 after that
    print("Level", level)
    Bridge.call("show_level", level)
    level = level + 1 if level < 13 else 1

    time.sleep(1)


App.run(user_loop=loop)
