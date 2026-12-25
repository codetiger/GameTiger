# Blocks, one of the games of the console. Copy this file to the folder "python" of the
# card to change it. See docs/python_api.md.
# Levels: Easy, Normal, Hard
from gametiger import *

COLUMNS = 10
ROWS = 20
CELL = 11
LEFT = 105
TOP = 10

START_LEVELS = (1, 4, 8)
LOCK_MS = 450           # On the ground, before a piece stays there
CLEAR_MS = 260          # For the animation of full rows
POINTS = (0, 100, 300, 500, 800)
CHEERS = ("", "", "Double", "Triple", "Four rows!")

BACKGROUND = 0x141A30
PANEL = 0x202848
WELL = 0x0B0F1E
DIM = 0x8C96BE

# The size of the square that a piece turns in, and its cells
SHAPES = (
    (4, ((0, 1), (1, 1), (2, 1), (3, 1))),
    (2, ((0, 0), (1, 0), (0, 1), (1, 1))),
    (3, ((1, 0), (0, 1), (1, 1), (2, 1))),
    (3, ((0, 0), (0, 1), (1, 1), (2, 1))),
    (3, ((2, 0), (0, 1), (1, 1), (2, 1))),
    (3, ((1, 0), (2, 0), (0, 1), (1, 1))),
    (3, ((0, 0), (1, 0), (1, 1), (2, 1))),
)
COLORS = (0x32BED2, 0xF0C832, 0xA050DC, 0x4169E1, 0xF08C28, 0x50BE50, 0xE64646)

# Korobeiniki, a Russian folk song
MELODY = ("Korobeiniki:d=8,o=4,b=140:4e5,b,c5,4d5,c5,b,4a,a,c5,4e5,d5,c5,4b.,c5,4d5,4e5,4c5,4a,2a,"
          "p,4d5,f5,4a5,g5,f5,4e5.,c5,4e5,d5,c5,4b,b,c5,4d5,4e5,4c5,4a,2a")
BASS = ("Korobeiniki:d=8,o=3,b=140:e,e4,e,e4,e,e4,e,e4,a,a4,a,a4,a,a4,a,a4,g#,g#4,g#,g#4,e,e4,e,e4,a,a4,a,a4,a,a4,a,a4,"
        "d,d4,d,d4,d,d4,d,d4,c,c4,c,c4,c,c4,c,c4,b2,b,b2,b,e,e4,e,e4,a,a4,a,a4,a,a4,a,a4")


def mix(color, other, part):
    # A color between two others
    result = 0
    for shift in (16, 8, 0):
        a = color >> shift & 255
        b = other >> shift & 255
        result |= int(a + (b - a) * part) << shift
    return result


def block(color):
    # Has the size of a cell, with the gap at the right and bottom, as screen.tiles
    # leaves no space between images
    light = "l" * 9 + "c"
    middle = "lcccccccd"
    rows = [light, "l" + middle] + ["lc" + "cccccc" + "cd"] * 6 + ["l" + middle, "c" + "d" * 9]
    return Image([row + "." for row in rows] + ["." * CELL], {"c": color, "l": mix(color, 0xFFFFFF, 0.45), "d": mix(color, 0, 0.35)})


def shadow(color):
    # Where the piece is going to land
    rows = ["c" * 10] + ["c........c"] * 8 + ["c" * 10]
    return Image(rows, {"c": mix(color, WELL, 0.45)})


BLOCKS = [None] + [block(color) for color in COLORS]
SHADOWS = [None] + [shadow(color) for color in COLORS]


def turn(cells, size):
    return [(size - 1 - y, x) for x, y in cells]


class Blocks(Game):
    def on_start(self):
        # The number of the piece in each cell, or 0
        self.board = bytearray(COLUMNS * ROWS)
        self.bag = []
        self.next = [self.draw_piece() for i in range(3)]
        self.held = 0
        self.lines = 0
        self.combo = 0
        self.full = []          # Rows that are just going away
        self.clear_ms = 0
        self.message = ""
        self.message_ms = 0
        self.set_speed()
        self.new_piece(self.take_next())
        self.set_key_repeat(170, 48)
        self.set_music(MELODY, BASS)
        self.wait_for_start()

    def set_speed(self):
        self.speed = START_LEVELS[self.level - 1] + self.lines // 10
        self.fall_ms = max(int(800 * 0.82 ** (self.speed - 1)), 40)

    # The pieces

    def draw_piece(self):
        # All seven pieces come once, before one of them comes again
        if not self.bag:
            self.bag = list(range(1, len(SHAPES) + 1))
        return self.bag.pop(random_int(len(self.bag)))

    def take_next(self):
        self.next.append(self.draw_piece())
        return self.next.pop(0)

    def new_piece(self, kind):
        self.kind = kind
        self.size, self.cells = SHAPES[kind - 1]
        self.x = self.shown_x = (COLUMNS - self.size) // 2
        self.y = self.shown_y = 0
        self.fallen = 0         # Time since the last row
        self.ground_ms = 0
        self.moves = 0          # On the ground
        self.is_fast = False    # Down has to be pressed again for each piece
        self.can_hold = True
        self.find_ground()
        if not self.fits(self.cells, self.x, self.y):
            self.shake(5, 500)
            self.game_over()

    def fits(self, cells, x, y):
        board = self.board
        for cx, cy in cells:
            cx += x
            cy += y
            if cx < 0 or cx >= COLUMNS or cy >= ROWS or (cy >= 0 and board[cx + cy * COLUMNS]):
                return False
        return True

    def find_ground(self):
        y = self.y
        while self.fits(self.cells, self.x, y + 1):
            y += 1
        self.ground = y

    def try_move(self, cells, x, y):
        if not self.fits(cells, x, y):
            return False
        self.cells = cells
        self.x = x
        self.y = y
        # Moving gives more time on the ground, but not forever
        if self.moves < 12:
            self.moves += 1
            self.ground_ms = 0
        self.find_ground()
        return True

    def rotate(self):
        cells = turn(self.cells, self.size)
        # Next to a wall or other pieces, it moves aside
        for x, y in ((0, 0), (-1, 0), (1, 0), (0, -1), (-1, -1), (1, -1), (-2, 0), (2, 0)):
            if self.try_move(cells, self.x + x, self.y + y):
                play_sound(SOUND_MOVE)
                return

    def hold(self):
        if not self.can_hold:
            return
        play_sound(SOUND_SELECT)
        kind = self.held or self.take_next()
        self.held = self.kind
        self.new_piece(kind)
        self.can_hold = False

    def drop(self):
        self.score += 2 * (self.ground - self.y)
        for cx, cy in self.cells:
            self.burst(LEFT + (self.x + cx) * CELL + 5, TOP + (self.ground + cy + 1) * CELL, 0xC8D2FF, 3, 50, 60)
        self.y = self.shown_y = self.ground
        self.shown_x = self.x
        self.shake(2, 120)
        self.place()

    def place(self):
        for cx, cy in self.cells:
            if self.y + cy >= 0:
                self.board[self.x + cx + (self.y + cy) * COLUMNS] = self.kind
        self.kind = 0
        self.full = [y for y in range(ROWS) if all(self.board[y * COLUMNS:(y + 1) * COLUMNS])]
        if not self.full:
            self.combo = 0
            play_sound(SOUND_DROP)
            self.new_piece(self.take_next())
            return
        count = len(self.full)
        self.clear_ms = 0
        self.score += (POINTS[count] + 50 * self.combo) * self.speed
        self.combo += 1
        self.message = CHEERS[count]
        if not self.message and self.combo > 1:
            self.message = "Combo " + str(self.combo)
        self.message_ms = 0
        for y in self.full:
            for x in range(0, COLUMNS, 2):
                color = COLORS[self.board[x + y * COLUMNS] - 1]
                self.burst(LEFT + x * CELL + CELL, TOP + y * CELL + 5, color, 12 // count, 110)
        play_sound(SOUND_WIN if count == 4 else SOUND_BONUS)
        if count == 4:
            self.shake(5, 400)

    def remove_rows(self):
        for y in self.full:
            # Everything above moves down
            self.board = bytearray(COLUMNS) + self.board[:y * COLUMNS] + self.board[(y + 1) * COLUMNS:]
        speed = self.speed
        self.lines += len(self.full)
        self.full = []
        self.set_speed()
        if self.speed > speed:
            self.message = "Level " + str(self.speed)
            self.message_ms = 0
        self.new_piece(self.take_next())

    # What the console calls

    def on_key(self, key):
        if not self.kind:
            return
        if key == KEY_LEFT or key == KEY_RIGHT:
            self.on_key_held(key)
        elif key == KEY_DOWN:
            self.is_fast = True
        elif key == KEY_UP:
            self.drop()
        elif key == KEY_A:
            self.rotate()
        elif key == KEY_B:
            self.hold()

    def on_key_held(self, key):
        if self.kind and (key == KEY_LEFT or key == KEY_RIGHT):
            self.try_move(self.cells, self.x + (1 if key == KEY_RIGHT else -1), self.y)

    def on_key_released(self, key):
        if key == KEY_DOWN:
            self.is_fast = False

    def on_update(self, ms):
        self.message_ms += ms
        if self.full:
            self.clear_ms += ms
            if self.clear_ms >= CLEAR_MS:
                self.remove_rows()
            return
        fall_ms = min(self.fall_ms, 45) if self.is_fast else self.fall_ms
        self.fallen += ms
        while self.fallen >= fall_ms and self.y < self.ground:
            self.fallen -= fall_ms
            self.y += 1
            self.ground_ms = 0
            self.score += self.is_fast
        if self.y == self.ground:
            self.fallen = 0
            self.ground_ms += ms
            if self.ground_ms >= LOCK_MS:
                self.place()
                return
        # The picture follows quickly, but not at once
        part = min(ms / 45, 1)
        self.shown_x += (self.x - self.shown_x) * part
        self.shown_y += (self.y - self.shown_y) * part

    # Drawing

    def draw_small(self, screen, kind, x, y):
        # In the middle of a place for 4 x 2 blocks
        if kind:
            size, cells = SHAPES[kind - 1]
            top = -CELL // 2 if size == 4 else 0
            screen.images(BLOCKS[kind], cells, x + (4 - size) * CELL // 2, y + top, CELL)

    def on_draw(self, screen):
        screen.clear(BACKGROUND)
        screen.round_rect(LEFT - 5, TOP - 5, COLUMNS * CELL + 9, ROWS * CELL + 9, 5, PANEL)
        screen.fill_rect(LEFT - 1, TOP - 1, COLUMNS * CELL + 1, ROWS * CELL + 1, WELL)
        for x in range(1, COLUMNS, 2):
            screen.fill_rect(LEFT + x * CELL - 1, TOP - 1, CELL, ROWS * CELL + 1, 0x101528)
        screen.tiles(BLOCKS, self.board, COLUMNS, LEFT, TOP)
        if self.kind:
            screen.images(SHADOWS[self.kind], self.cells, LEFT + self.x * CELL, TOP + self.ground * CELL, CELL)
            screen.images(BLOCKS[self.kind], self.cells, LEFT + self.shown_x * CELL, TOP + self.shown_y * CELL, CELL)
        for y in self.full:
            # Flashes, and closes from both sides
            width = int(COLUMNS * CELL * (1 - ease(self.clear_ms / CLEAR_MS)))
            screen.fill_rect(LEFT - 1, TOP + y * CELL - 1, COLUMNS * CELL + 1, CELL, WELL)
            screen.fill_rect(LEFT + (COLUMNS * CELL - width) // 2, TOP + y * CELL, width, CELL - 1, 0xFFFFFF)

        screen.round_rect(12, 26, 76, 46, 6, PANEL)
        screen.text("Hold", 14, 6, font=SMALL, color=DIM)
        self.draw_small(screen, self.held, 28, 38)
        for name, value, y in (("Score", self.score, 84), ("Best", max(self.high_score, self.score), 126),
                               ("Rows", self.lines, 168)):
            screen.text(name, 14, y, font=SMALL, color=DIM)
            screen.text(value, 14, y + 15, font=NORMAL, color=0xFFFFFF)
        screen.round_rect(232, 26, 76, 128, 6, PANEL)
        screen.text("Next", 234, 6, font=SMALL, color=DIM)
        for i in range(3):
            self.draw_small(screen, self.next[i], 248, 40 + i * 40)
        screen.text("Level", 234, 168, font=SMALL, color=DIM)
        screen.text(self.speed, 234, 183, font=NORMAL, color=0xFFFFFF)

        if self.message and self.message_ms < 900:
            x = LEFT + COLUMNS * CELL // 2 - text_width(self.message, NORMAL) // 2
            screen.text(self.message, x, 90 - self.message_ms // 30, font=NORMAL, color=0xFFBE3C)


run(Blocks)
