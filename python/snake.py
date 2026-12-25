# Snake, as an example of a game on a board. See docs/python_api.md.
from gametiger import *

COLUMNS = 30
ROWS = 20
LEFT = 10
TOP = 30
CELL = 10

DARK = 0x1F1F1F
LIGHT = 0x9DC38C

BLOCK = Image((
    "##########",
    "#........#",
    "#.######.#",
    "#.######.#",
    "#.######.#",
    "#.######.#",
    "#.######.#",
    "#.######.#",
    "#........#",
    "##########",
), {"#": DARK})

MOVES = {KEY_UP: (0, -1), KEY_DOWN: (0, 1), KEY_LEFT: (-1, 0), KEY_RIGHT: (1, 0)}


class Snake(Game):
    def on_start(self):
        # The head comes first
        self.body = [(15, 10), (14, 10), (13, 10)]
        self.move = self.next_move = MOVES[KEY_RIGHT]
        self.place_food()
        self.set_tick_time(150)
        self.wait_for_start()

    def place_food(self):
        while True:
            self.food = (random_int(COLUMNS), random_int(ROWS))
            if self.food not in self.body:
                return

    def on_key(self, key):
        if key in MOVES:
            x, y = MOVES[key]
            # The snake cannot turn back into itself
            if (-x, -y) != self.move:
                self.next_move = (x, y)

    def on_tick(self):
        self.move = self.next_move
        x, y = self.body[0]
        head = (x + self.move[0], y + self.move[1])
        # The end of the snake moves away
        if head in self.body[:-1] or not (0 <= head[0] < COLUMNS and 0 <= head[1] < ROWS):
            self.game_over()
            return
        self.body.insert(0, head)
        if head == self.food:
            self.score += 1
            play_sound(SOUND_PICKUP)
            if len(self.body) == COLUMNS * ROWS:
                self.game_won()
                return
            self.place_food()
            # A bit faster each time
            self.set_tick_time(max(150 - 2 * self.score, 60))
        else:
            self.body.pop()

    def on_draw(self, screen):
        screen.clear(LIGHT)
        screen.text("Snake", LEFT, 8)
        screen.text_right(self.score, 250, 8)
        screen.rect(LEFT - 2, TOP - 2, COLUMNS * CELL + 4, ROWS * CELL + 4, DARK)
        # One call for the whole snake is much faster than one for each part
        screen.images(BLOCK, self.body, LEFT, TOP, CELL)
        screen.image(BLOCK, LEFT + self.food[0] * CELL, TOP + self.food[1] * CELL)


run(Snake)
