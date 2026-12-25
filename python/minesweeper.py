# Minesweeper, one of the games of the console. Copy this file to the folder "python"
# of the card to change it. See docs/python_api.md.
# Levels: Easy, Medium, Hard
from gametiger import *

# Columns, rows, size of a cell, and mines of each level
LEVELS = ((13, 8, 24, 13), (15, 10, 20, 24), (20, 13, 16, 45))
HEADER = 32

# What a cell looks like. 0 to 8 are open cells with the number of mines around them.
CLOSED = 9
FLAG = 10
MINE = 11
WRONG = 12

BACKGROUND = 0x141A30
CLOSED_COLOR = 0x46548C
OPEN_COLOR = 0x1C2442
NUMBERS = (0, 0x6EAAFF, 0x5FD26E, 0xFF6E64, 0xBE82FF, 0xFFA03C, 0x46D2D2, 0xF0F0F0, 0xAAAAAA)

# Five columns and seven rows each
SIGNS = {
    1: "..#...##....#....#....#....#...###.",
    2: ".###.#...#....#...#...#...#...#####",
    3: "#####...#...#.....#.....##...#.###.",
    4: "...#...##..#.#.#..#.#####...#....#.",
    5: "######....####.....#....##...#.###.",
    6: "..##..#...#....####.#...##...#.###.",
    7: "#####....#...#...#...#....#....#...",
    8: ".###.#...##...#.###.#...##...#.###.",
    FLAG: ".#....###..####..###..#....#....#..",
    MINE: "..#..#.#.#.###.#####.###.#.#.#..#..",
    WRONG: ".....#...#.#.#...#...#.#.#...#.....",
}


def cell_image(kind, size):
    is_raised = kind in (CLOSED, FLAG, WRONG)
    rows = []
    for y in range(size):
        if is_raised:
            if y == 0:
                row = "l" * (size - 1) + "."
            elif y == size - 2:
                row = "l" + "d" * (size - 2) + "."
            elif y == size - 1:
                row = "." * size
            else:
                row = "l" + "c" * (size - 3) + "d."
        else:
            row = "." * size if y == size - 1 else "c" * (size - 1) + "."
        rows.append(row)
    if kind in SIGNS:
        # Each dot of a sign is 2 x 2 pixels
        left = (size - 11) // 2
        top = (size - 15) // 2
        for y in range(14):
            line = SIGNS[kind][y // 2 * 5:y // 2 * 5 + 5]
            row = rows[top + y]
            sign = ""
            for x in range(10):
                sign += "n" if line[x // 2] == "#" else row[left + x]
            rows[top + y] = row[:left] + sign + row[left + 10:]
    if kind < CLOSED:
        color = NUMBERS[kind]
    else:
        color = {CLOSED: 0, FLAG: 0xFFBE3C, MINE: 0xFF5A46, WRONG: 0xFF5A46}[kind]
    return Image(rows, {"c": CLOSED_COLOR if is_raised else OPEN_COLOR, "l": 0x6E7DBE, "d": 0x323C69, "n": color})


class Minesweeper(Game):
    def __init__(self):
        self.columns, self.rows, self.cell, self.mine_count = LEVELS[self.level - 1]
        self.images = [cell_image(kind, self.cell) for kind in range(WRONG + 1)]
        self.left = (WIDTH - self.columns * self.cell) // 2
        self.top = HEADER + (HEIGHT - HEADER - self.rows * self.cell) // 2

    def on_start(self):
        count = self.columns * self.rows
        self.shown = bytearray([CLOSED] * count)    # What the player sees
        self.is_open = bytearray(count)             # Is a bit ahead of that
        self.near = None                            # The mines come after the first cell
        self.mines = []
        self.changes = []       # When a cell gets a new look: time, cell, look
        self.time = 0
        self.play_ms = 0
        self.ending = 0         # Time until the end, once the game is decided
        self.x = self.columns // 2
        self.y = self.rows // 2
        self.shown_x = self.x
        self.shown_y = self.y
        self.set_key_repeat(250, 72)

    def around(self, index):
        x = index % self.columns
        y = index // self.columns
        return [nx + ny * self.columns for ny in range(max(y - 1, 0), min(y + 2, self.rows))
                for nx in range(max(x - 1, 0), min(x + 2, self.columns)) if nx != x or ny != y]

    def distance(self, a, b):
        return max(abs(a % self.columns - b % self.columns), abs(a // self.columns - b // self.columns))

    def place_mines(self, first):
        # Never on the first cell or next to it, so that there is something to go on
        free = [i for i in range(self.columns * self.rows) if self.distance(i, first) > 1]
        self.near = bytearray(self.columns * self.rows)
        for i in range(self.mine_count):
            self.mines.append(free.pop(random_int(len(free))))
        for mine in self.mines:
            for i in self.around(mine):
                self.near[i] += 1

    def open(self, first):
        # Opens a cell, and the ones around it if no mine is near, and so on
        if self.is_open[first] or self.shown[first] == FLAG:
            return
        if self.near is None:
            self.place_mines(first)
        if first in self.mines:
            self.lose(first)
            return
        self.is_open[first] = 1
        cells = [first]
        for index in cells:     # Grows while it goes on
            self.changes.append((self.time + 28 * self.distance(first, index), index, self.near[index]))
            if self.near[index] == 0:
                for i in self.around(index):
                    if not self.is_open[i]:
                        self.is_open[i] = 1
                        cells.append(i)
        play_sound(SOUND_PICKUP if len(cells) > 8 else SOUND_MOVE)
        if sum(self.is_open) == len(self.is_open) - self.mine_count:
            self.win(first)

    def open_around(self, index):
        # On a number with enough flags around it, opens the rest
        cells = self.around(index)
        if self.shown[index] == 0 or sum(self.shown[i] == FLAG for i in cells) != self.near[index]:
            return
        for i in cells:
            if not self.ending:
                self.open(i)

    def lose(self, first):
        self.changes = []
        self.is_won = False
        for mine in self.mines:
            if self.shown[mine] != FLAG:
                self.changes.append((self.time + 60 * self.distance(first, mine), mine, MINE))
        for i in range(len(self.shown)):
            if self.shown[i] == FLAG and i not in self.mines:
                self.changes.append((self.time, i, WRONG))
        self.ending = 1100
        play_sound(SOUND_EXPLOSION)
        self.shake(6, 600)

    def win(self, last):
        self.is_won = True
        for mine in self.mines:
            self.changes.append((self.time + 40 * self.distance(last, mine), mine, FLAG))
        self.ending = 1200
        # More points for a quick player
        seconds = self.play_ms // 1000
        self.score = self.level * (100 + max(300 - seconds, 0))
        play_sound(SOUND_BONUS)

    def on_key(self, key):
        if self.ending:
            return
        index = self.x + self.y * self.columns
        if key == KEY_A:
            if self.shown[index] < CLOSED:
                self.open_around(index)
            else:
                self.open(index)
        elif key == KEY_B:
            if self.shown[index] in (CLOSED, FLAG) and not self.is_open[index]:
                self.shown[index] = CLOSED + FLAG - self.shown[index]
                play_sound(SOUND_CLICK)
        else:
            self.on_key_held(key)

    def on_key_held(self, key):
        if key == KEY_LEFT:
            self.x = max(self.x - 1, 0)
        elif key == KEY_RIGHT:
            self.x = min(self.x + 1, self.columns - 1)
        elif key == KEY_UP:
            self.y = max(self.y - 1, 0)
        elif key == KEY_DOWN:
            self.y = min(self.y + 1, self.rows - 1)

    def on_update(self, ms):
        self.time += ms
        if self.changes:
            waiting = []
            for change in self.changes:
                time, index, look = change
                if time > self.time:
                    waiting.append(change)
                    continue
                self.shown[index] = look
                if look == MINE or (look == FLAG and self.ending):
                    self.burst(self.left + (index % self.columns + 0.5) * self.cell, self.top + (index // self.columns + 0.5) * self.cell,
                               0xFF7832 if look == MINE else 0xFFBE3C, 6, 90)
            self.changes = waiting
        if self.ending:
            self.ending -= ms
            if self.ending <= 0:
                self.ending = 1
                if self.is_won:
                    self.game_won("All mines found")
                else:
                    self.game_over("Boom!")
        elif self.near is not None:
            self.play_ms += ms
        # The frame follows quickly, but not at once
        part = min(ms / 40, 1)
        self.shown_x += (self.x - self.shown_x) * part
        self.shown_y += (self.y - self.shown_y) * part

    def on_draw(self, screen):
        screen.clear(BACKGROUND)
        screen.tiles(self.images, self.shown, self.columns, self.left, self.top)
        if not self.ending:
            x = self.left + self.shown_x * self.cell
            y = self.top + self.shown_y * self.cell
            for i in range(2):
                screen.rect(x - 1 - i, y - 1 - i, self.cell + 1 + 2 * i, self.cell + 1 + 2 * i, 0xFFFFFF)

        flags = 0
        for look in self.shown:
            flags += look == FLAG
        screen.text("Mines", 12, 8, font=SMALL, color=0x8C96BE)
        screen.text(self.mine_count - flags, 58, 4, font=NORMAL, color=0xFFBE3C)
        seconds = self.play_ms // 1000
        screen.text("Time", 120, 8, font=SMALL, color=0x8C96BE)
        screen.text("%d:%02d" % (seconds // 60, seconds % 60), 158, 4, font=NORMAL, color=0xFFFFFF)


run(Minesweeper)
