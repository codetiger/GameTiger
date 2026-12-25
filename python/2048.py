# 2048, one of the games of the console. Copy this file to the folder "python" of the
# card to change it. See docs/python_api.md.
from gametiger import *

SIZE = 4
CELL = 57
TILE = 52
LEFT = 9
TOP = 9
CENTER = TILE // 2

SLIDE_MS = 110
POP_MS = 130
UNDOS = 3

BACKGROUND = 0x141A30
PANEL = 0x202848
EMPTY = 0x2A3358
DIM = 0x8C96BE

# For 2, 4, 8 and so on. All larger tiles look like the last one.
COLORS = (EMPTY, 0x4B5A96, 0x3C78BE, 0x28A0AA, 0x32AA6E, 0x78AF37, 0xC8AA28, 0xEB9628,
          0xEB6E32, 0xE1463C, 0xD73778, 0xAF3CD7, 0x6E46F0)

# The cells of each row or column, starting where the tiles slide to
LINES = {
    KEY_LEFT: [[y * SIZE + x for x in range(SIZE)] for y in range(SIZE)],
    KEY_RIGHT: [[y * SIZE + x for x in range(SIZE - 1, -1, -1)] for y in range(SIZE)],
    KEY_UP: [[y * SIZE + x for y in range(SIZE)] for x in range(SIZE)],
    KEY_DOWN: [[y * SIZE + x for y in range(SIZE - 1, -1, -1)] for x in range(SIZE)],
}


def place(index):
    return LEFT + index % SIZE * CELL, TOP + index // SIZE * CELL


class Slide2048(Game):
    def __init__(self):
        self.is_first = True

    def on_start(self):
        # A tile is stored as 1 for 2, 2 for 4, 3 for 8, and so on
        self.board = [0] * (SIZE * SIZE)
        self.undos = UNDOS
        self.before = None      # The score and board before the last move
        self.message = ""
        self.message_ms = 0
        self.slides = []        # Tiles on their way: value, from, to
        self.pops = []          # Cells where a tile has just appeared
        self.time = SLIDE_MS + POP_MS
        # Goes on with the last game, but only after the console was off or in the list
        saved = self.load_data() if self.is_first else None
        self.is_first = False
        if saved:
            self.score, self.undos, self.board = saved
        else:
            self.add_tile()
            self.add_tile()
            self.save()

    def add_tile(self):
        empty = [i for i in range(SIZE * SIZE) if not self.board[i]]
        index = empty[random_int(len(empty))]
        self.board[index] = 1 if random_int(10) else 2
        self.pops.append(index)

    def can_move(self):
        board = self.board
        for i in range(SIZE * SIZE):
            if (not board[i] or (i % SIZE < SIZE - 1 and board[i] == board[i + 1])
                    or (i < SIZE * (SIZE - 1) and board[i] == board[i + SIZE])):
                return True
        return False

    def slide(self, key):
        board = [0] * (SIZE * SIZE)
        slides = []
        merged = []
        points = 0
        for line in LINES[key]:
            count = 0
            last = None     # Where the next tile could merge
            for i in line:
                value = self.board[i]
                if not value:
                    continue
                if last is not None and board[last] == value:
                    board[last] += 1
                    points += 1 << board[last]
                    merged.append(last)
                    slides.append((value, i, last))
                    last = None     # Each tile merges only once
                else:
                    last = line[count]
                    count += 1
                    board[last] = value
                    slides.append((value, i, last))
        if board == self.board:
            return
        self.before = (self.score, self.board)
        biggest = max(self.board)
        self.board = board
        self.score += points
        self.slides = slides
        self.pops = merged
        self.time = 0
        play_sound(SOUND_PICKUP if merged else SOUND_MOVE)
        for i in merged:
            if board[i] >= 6:
                x, y = place(i)
                self.burst(x + CENTER, y + CENTER, COLORS[min(board[i], len(COLORS) - 1)], 2 * board[i], 120)
        if max(board) > biggest and max(board) >= 9:
            self.message = str(1 << max(board)) + "!"
            self.message_ms = 1500
            if max(board) >= 11:
                self.shake(5, 400)
                play_sound(SOUND_WIN)
        self.add_tile()
        if self.can_move():
            self.save()
        else:
            self.save_data(None)
            self.game_over("No more moves")

    def save(self):
        self.save_data((self.score, self.undos, self.board))

    def undo(self):
        if not self.before or not self.undos:
            return
        play_sound(SOUND_CLICK)
        self.score, self.board = self.before
        self.before = None
        self.undos -= 1
        self.slides = []
        self.pops = []
        self.save()

    def on_key(self, key):
        if key in LINES:
            self.slide(key)
        elif key == KEY_B:
            self.undo()

    def on_update(self, ms):
        self.time += ms
        self.message_ms -= ms

    def draw_tile(self, screen, value, x, y, size=TILE):
        edge = (TILE - size) // 2
        screen.round_rect(x + edge, y + edge, size, size, 8, COLORS[min(value, len(COLORS) - 1)])
        if value and size > 30:
            font, height = (LARGE, 37) if value < 7 else (NORMAL, 24) if value < 14 else (SMALL, 18)
            text = str(1 << value)
            screen.text(text, x + (TILE - text_width(text, font)) // 2, y + (TILE - height) // 2, font=font, color=0xFFFFFF)

    def on_draw(self, screen):
        screen.clear(BACKGROUND)
        screen.round_rect(3, 3, 4 * CELL + 7, 4 * CELL + 7, 10, PANEL)
        # A game that is over does not move any more, so show its last picture
        time = self.time if self.is_playing() else SLIDE_MS + POP_MS
        if time < SLIDE_MS:
            for i in range(SIZE * SIZE):
                x, y = place(i)
                screen.round_rect(x, y, TILE, TILE, 8, EMPTY)
            part = ease(time / SLIDE_MS)
            for value, start, end in self.slides:
                x, y = place(start)
                end_x, end_y = place(end)
                self.draw_tile(screen, value, lerp(x, end_x, part), lerp(y, end_y, part))
        else:
            part = (time - SLIDE_MS) / POP_MS
            for i in range(SIZE * SIZE):
                x, y = place(i)
                size = TILE
                if part < 1 and i in self.pops:
                    screen.round_rect(x, y, TILE, TILE, 8, EMPTY)
                    if i == self.pops[-1]:      # The new one grows
                        size = int(TILE * ease(part))
                    else:                       # The merged ones jump
                        size = TILE + int(16 * part * (1 - part)) * 2
                self.draw_tile(screen, self.board[i], x, y, size)

        for name, value, y in (("Score", self.score, 30), ("Best", max(self.high_score, self.score), 80)):
            screen.text(name, 248, y, font=SMALL, color=DIM)
            text = str(value)
            screen.text(text, 248, y + 15, font=NORMAL if len(text) < 7 else SMALL, color=0xFFFFFF)
        screen.text("Undo", 248, 150, font=SMALL, color=DIM)
        for i in range(UNDOS):
            screen.circle(255 + 18 * i, 178, 6, 0xFFBE3C if i < self.undos else PANEL)
        screen.text("with B", 248, 190, font=SMALL, color=DIM)

        if self.message_ms > 0:
            width = text_width(self.message, LARGE)
            screen.round_rect(120 - width // 2 - 14, 98, width + 28, 44, 10, 0xFFBE3C)
            screen.text(self.message, 120 - width // 2, 101, font=LARGE, color=0x141A30)


run(Slide2048)
