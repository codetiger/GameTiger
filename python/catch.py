# Catch the falling fruit. A small game to start from, see docs/python_api.md.
from gametiger import *

BASKET_WIDTH = 48
BASKET_Y = 216

APPLE = Image((
    ".....gg.....",
    "....g.......",
    "..rrrrrrrr..",
    ".rrwrrrrrrr.",
    "rrwwrrrrrrrr",
    "rrwrrrrrrrrr",
    "rrrrrrrrrrrr",
    "rrrrrrrrrrrr",
    ".rrrrrrrrrr.",
    ".rrrrrrrrrr.",
    "..rrrrrrrr..",
    "...rrrrrr...",
), {"r": 0xE03030, "g": 0x40A040, "w": 0xFFC0C0})


class Catch(Game):
    def on_start(self):
        self.x = (WIDTH - BASKET_WIDTH) // 2
        self.new_apple()
        self.set_tick_time(20)
        self.set_music("Catch:d=8,o=5,b=140:c,e,g,e,f,a,4g,e,g,c6,g,f,d,4c")
        self.wait_for_start()

    def new_apple(self):
        self.apple_x = random_int(WIDTH - APPLE.width)
        self.apple_y = self.last_y = 24.0

    def on_tick(self):
        if self.is_held(KEY_LEFT):
            self.x = max(self.x - 5, 0)
        if self.is_held(KEY_RIGHT):
            self.x = min(self.x + 5, WIDTH - BASKET_WIDTH)

        self.last_y = self.apple_y
        self.apple_y += 2 + self.score * 0.2
        if self.apple_y + APPLE.height < BASKET_Y:
            return
        if self.x - APPLE.width < self.apple_x < self.x + BASKET_WIDTH:
            self.score += 1
            play_sound(SOUND_PICKUP)
            self.burst(self.apple_x + 6, BASKET_Y, 0xE03030)
            self.new_apple()
        else:
            self.shake()
            self.game_over()

    def on_draw(self, screen):
        screen.clear(0x142850)
        screen.text_center("Score " + str(self.score), 4, font=NORMAL)
        screen.fill_rect(self.x, BASKET_Y, BASKET_WIDTH, 8, 0xC08040)
        # Between its last two places, so that it moves smoothly
        screen.image(APPLE, self.apple_x, lerp(self.last_y, self.apple_y, self.tick_part))


run(Catch)
