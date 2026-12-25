# Garden Snake, one of the games of the console. Copy this file to the folder "python"
# of the card to change it. See docs/python_api.md.
# Levels: Meadow, Fence, Maze
from math import sin
from gametiger import *

CELL = 16
COLUMNS = 20
ROWS = 13
TOP = 32

MOVES = {KEY_UP: (0, -1), KEY_DOWN: (0, 1), KEY_LEFT: (-1, 0), KEY_RIGHT: (1, 0)}

# What is in a cell of the board. The grass has two colors, like a chess board.
GRASS = 0
BUSH = 2
SNAKE = 4

# In the maze: where bushes start, how many there are, and their direction
MAZE = ((3, 3, 5, 1, 0), (12, 3, 5, 1, 0), (3, 9, 5, 1, 0), (12, 9, 5, 1, 0),
        (0, 6, 3, 1, 0), (17, 6, 3, 1, 0))


def ball(size, colors):
    # A round image with a dark edge and a light spot
    rows = []
    for y in range(size):
        row = ""
        for x in range(size):
            distance = (2 * x - size + 1) ** 2 + (2 * y - size + 1) ** 2
            if distance > size * size:
                row += "."
            elif distance > (size - 3) ** 2:
                row += "d"
            elif (x - size * 0.35) ** 2 + (y - size * 0.35) ** 2 < size * 0.2:
                row += "l"
            else:
                row += "c"
        rows.append(row)
    return Image(rows, colors)


def tile(colors):
    # The pattern looks random, but is always the same
    return Image(["".join("abc"[max(0, (x * 7 + y * 13 + x * y) % 19 - 16)] for x in range(CELL))
                  for y in range(CELL)], colors)


def bush():
    rows = []
    for y in range(CELL):
        row = ""
        for x in range(CELL):
            edge = min(x, y, CELL - 1 - x, CELL - 1 - y)
            if edge == 0:
                row += "d"
            else:
                row += "dclc"[(x * 5 + y * 3 + x * y // 3) % 4]
        rows.append(row)
    return Image(rows, {"d": 0x1E5A32, "c": 0x2D7A3E, "l": 0x46A050})


TILES = [
    tile({"a": 0x9CCB5A, "b": 0x8ABB4C, "c": 0xB4DC74}),
    tile({"a": 0x92C152, "b": 0x82B246, "c": 0xA8D26A}),
    bush(), None, None, None,
]
# The snake is drawn on top of the grass
TILES[SNAKE] = TILES[0]
TILES[SNAKE + 1] = TILES[1]

BODY = ball(14, {"d": 0x2B4C9B, "c": 0x4678DC, "l": 0x8CB4FF})
HEAD = ball(16, {"d": 0x2B4C9B, "c": 0x5A8CF0, "l": 0x8CB4FF})

FRUIT = (
    "......gg......",
    "......g.gg....",
    "......ggg.....",
    "...dddgddd....",
    "..dcccccccd...",
    ".dcllcccccdd..",
    ".dclccccccccd.",
    ".dclccccccccd.",
    ".dccccccccccd.",
    ".dccccccccccd.",
    "..dccccccccd..",
    "..ddccccccdd..",
    "....dddddd....",
    "..............",
)
APPLE = Image(FRUIT, {"g": 0x327832, "d": 0x961E28, "c": 0xE63C3C, "l": 0xFFB4AA})
GOLD = Image(FRUIT, {"g": 0x327832, "d": 0xB4780A, "c": 0xFFC828, "l": 0xFFFADC})
BERRY = Image(FRUIT, {"g": 0x327832, "d": 0x5A2382, "c": 0x9646C8, "l": 0xE6BEFF})

# How long the special fruits stay
GOLD_MS = 7000
BERRY_MS = 9000


def direction(a, b):
    # From a cell to the next one, which can be on the other side of the board
    if abs(b - a) > 1:
        return -1 if b > a else 1
    return b - a


class GardenSnake(Game):
    def on_start(self):
        self.board = bytearray((x + y) % 2 for y in range(ROWS) for x in range(COLUMNS))
        self.plant()
        # The tail comes first. The last cell is the one that the head goes to.
        self.body = [(8, 7), (9, 7), (10, 7)]
        for cell in self.body:
            self.board[cell[0] + cell[1] * COLUMNS] += SNAKE
        # The same in halves of a cell and with the places in between, for drawing
        self.path = [(16, 14), (17, 14), (18, 14), (19, 14), (20, 14)]
        self.last = self.body[-1]
        self.old_tail = None
        self.move = (1, 0)
        self.turns = []
        self.part = 1.0     # Of the way to the next cell
        self.waited = 0     # In front of an obstacle
        self.grow = 0
        self.eaten = 0
        self.time = 0
        self.special = None
        self.special_ms = 0
        self.apple = self.free_cell()
        self.wait_for_start()

    def plant(self):
        bushes = ()
        if self.level == 2:
            bushes = ((0, 0, COLUMNS, 1, 0), (0, ROWS - 1, COLUMNS, 1, 0),
                      (0, 1, ROWS - 2, 0, 1), (COLUMNS - 1, 1, ROWS - 2, 0, 1))
        elif self.level == 3:
            bushes = MAZE
        for x, y, count, dx, dy in bushes:
            for i in range(count):
                self.board[x + i * dx + (y + i * dy) * COLUMNS] = BUSH

    def free_cell(self):
        # A cell without anything in it, or None if the snake is everywhere
        start = random_int(COLUMNS * ROWS)
        for i in range(COLUMNS * ROWS):
            index = (start + i * 7) % (COLUMNS * ROWS)
            cell = (index % COLUMNS, index // COLUMNS)
            if self.board[index] < BUSH and cell != self.special:
                return cell
        return None

    def on_key(self, key):
        if key in MOVES:
            # Remembers two turns, for quick players
            x, y = MOVES[key]
            last = self.turns[-1] if self.turns else self.move
            if len(self.turns) < 2 and x * last[0] + y * last[1] == 0:
                self.turns.append((x, y))
        elif key == KEY_B:
            self.pause()

    def on_update(self, ms):
        self.time += ms
        if self.special:
            self.special_ms -= ms
            if self.special_ms <= 0:
                self.special = None
        # Faster with each fruit, and while A is held
        step_ms = max(200 - 3 * self.eaten, 95)
        if self.is_held(KEY_A):
            step_ms *= 0.45
        if self.part < 1:
            self.part += ms / step_ms
            if self.part < 1:
                return
            self.arrive()
        if self.is_playing():
            self.leave(ms)

    def arrive(self):
        x, y = self.body[-1]
        dx, dy = self.move
        self.path.append((2 * x - dx, 2 * y - dy))
        self.path.append((2 * x, 2 * y))
        self.last = (x, y)
        self.old_tail = None
        cell = self.last
        if cell == self.apple:
            self.eat(1, 1, 0xE63C3C, SOUND_PICKUP)
            self.apple = self.free_cell()
            if self.apple is None:
                self.game_won("The garden is full")
            elif self.eaten % 5 == 0 and not self.special:
                self.special = self.free_cell()
                # A berry makes a long snake shorter
                self.is_berry = len(self.body) > 15 and self.eaten % 10 == 0
                self.special_ms = BERRY_MS if self.is_berry else GOLD_MS
        elif cell == self.special:
            self.special = None
            if self.is_berry:
                self.eat(3, 0, 0xB464E6, SOUND_BONUS)
                for i in range(6):
                    x, y = self.body[0]
                    self.burst(x * CELL + 8, TOP + y * CELL + 8, 0x4678DC, 5, 60)
                    self.drop_tail()
            else:
                self.eat(5, 1, 0xFFC828, SOUND_BONUS)

    def eat(self, points, grow, color, sound):
        self.score += points
        self.grow += grow
        self.eaten += 1
        self.burst(self.last[0] * CELL + 8, TOP + self.last[1] * CELL + 8, color, 14)
        play_sound(sound)

    def drop_tail(self):
        x, y = self.body.pop(0)
        self.board[x + y * COLUMNS] -= SNAKE
        del self.path[:2]
        return x, y

    def leave(self, ms):
        # The head goes on to the next cell
        if self.turns:
            self.move = self.turns.pop(0)
        x = (self.last[0] + self.move[0]) % COLUMNS
        y = (self.last[1] + self.move[1]) % ROWS
        # The end of the tail moves away
        is_tail = (x, y) == self.body[0] and not self.grow
        if self.board[x + y * COLUMNS] >= BUSH and not is_tail:
            # A last moment to turn away
            self.waited += ms
            if self.waited > 160:
                self.shake(6, 400)
                self.burst(self.last[0] * CELL + 8, TOP + self.last[1] * CELL + 8, 0x4678DC, 30, 120)
                self.game_over()
            return
        self.waited = 0
        self.part = 0
        if self.grow:
            self.grow -= 1
        else:
            self.old_tail = self.drop_tail()
        self.body.append((x, y))
        self.board[x + y * COLUMNS] += SNAKE

    def glide(self, screen, image, a, b):
        # Between two cells. Over the edge, it is on both sides.
        dx = direction(a[0], b[0])
        dy = direction(a[1], b[1])
        edge = (CELL - image.width) // 2
        x = (a[0] + dx * self.part) * CELL + edge
        y = (a[1] + dy * self.part) * CELL + edge + TOP
        screen.image(image, x, y)
        if a[0] + dx != b[0] or a[1] + dy != b[1]:
            x = (b[0] - dx * (1 - self.part)) * CELL + edge
            y = (b[1] - dy * (1 - self.part)) * CELL + edge + TOP
            screen.image(image, x, y)
        return x, y

    def on_draw(self, screen):
        screen.tiles(TILES, self.board, COLUMNS, 0, TOP)
        hop = 2 * sin(self.time / 200)
        if self.apple:
            screen.image(APPLE, self.apple[0] * CELL + 1, TOP + self.apple[1] * CELL + hop)
        # Blinks before it goes away
        if self.special and (self.special_ms > 2000 or self.special_ms % 300 > 100):
            image = BERRY if self.is_berry else GOLD
            screen.image(image, self.special[0] * CELL + 1, TOP + self.special[1] * CELL - hop)

        if self.old_tail:
            self.glide(screen, BODY, self.old_tail, self.body[0])
        screen.images(BODY, self.path, 1, TOP + 1, CELL // 2)
        x, y = self.glide(screen, HEAD, self.last, self.body[-1])
        dx, dy = self.move
        for side in (-4, 4):
            eye_x = x + 8 + 3 * dx + side * dy
            eye_y = y + 8 + 3 * dy + side * dx
            screen.circle(eye_x, eye_y, 3, 0xFFFFFF)
            screen.fill_rect(eye_x - 1 + dx, eye_y - 1 + dy, 2, 2, 0x101828)

        # Also hides what is above the board
        screen.fill_rect(-10, -10, WIDTH + 20, TOP + 10, 0x1E3C28)
        screen.image(APPLE, 8, 9)
        screen.text(self.score, 28, 4, font=NORMAL, color=0xFFFFFF)
        screen.text("Best " + str(max(self.high_score, self.score)), 90, 8, font=SMALL, color=0x9CCB5A)
        if self.special:
            # The time that is left
            total = BERRY_MS if self.is_berry else GOLD_MS
            color = 0xB464E6 if self.is_berry else 0xFFC828
            screen.round_rect(180, 13, 80, 6, 3, 0x0F2316)
            screen.round_rect(180, 13, max(80 * self.special_ms // total, 6), 6, 3, color)


run(GardenSnake)
