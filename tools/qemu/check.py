# Shows which keys are held, and counts how often it was started. For tools/qemu/test.py.
from gametiger import *

KEYS = (("Up", KEY_UP), ("Down", KEY_DOWN), ("Left", KEY_LEFT), ("Right", KEY_RIGHT), ("A", KEY_A), ("B", KEY_B))


class Check(Game):
    def on_start(self):
        self.starts = self.load_data(0) + 1
        self.save_data(self.starts)

    def on_draw(self, screen):
        screen.clear(0x142850)
        screen.text_center("Start " + str(self.starts), 8, font=NORMAL)
        for i, (name, key) in enumerate(KEYS):
            y = 44 + i * 30
            screen.round_rect(20, y, 24, 24, 6, 0x40C040 if self.is_held(key) else 0x405080)
            screen.text(name, 60, y, font=NORMAL)
        screen.circle(230, 120, 50, 0xE0A020)
        screen.ring(230, 120, 70, 4, 0xFFFFFF, 0.75)


run(Check)
