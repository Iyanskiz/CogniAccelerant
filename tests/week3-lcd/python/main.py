# week 3 test: shows fake game scores on the lcd with the trend arrow

from arduino.app_utils import *
import time

UP = "\x01"
DOWN = "\x02"

# pretend games so you can see the trend go up then down
FAKE_SCORES = [3, 4, 4, 5, 6, 6, 7, 8, 7, 6, 5, 4]
scores = []


# compares your last 3 games to the 3 before that
def get_trend():
    if len(scores) < 6:
        return "Trend: - wait"
    recent = sum(scores[-3:]) / 3
    before = sum(scores[-6:-3]) / 3
    if recent > before:
        return f"Trend: {UP} better"
    if recent < before:
        return f"Trend: {DOWN} worse"
    return "Trend: - same"


def loop():
    print("LCD should say: LCD works!")
    Bridge.call("lcd_show", "LCD works!", "16x2 TC1602A")
    time.sleep(3)

    scores.clear()
    for score in FAKE_SCORES:
        scores.append(score)
        top = f"Score:{score:<3} Hi:{max(scores)}"
        bottom = get_trend()
        print(top, "|", bottom.replace(UP, "^").replace(DOWN, "v"))
        Bridge.call("lcd_show", top, bottom)
        time.sleep(2)


App.run(user_loop=loop)
