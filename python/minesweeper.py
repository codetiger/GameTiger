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

# The numbers of the fonts NORMAL and SMALL, and the other signs. Each digit is a pixel,
# from 0 for the color of the cell to 3 for the color of the sign. As a part of the
# images of the cells, they are much faster than a text for each cell.
BIG_SIGNS = {
    1: "000012200000000233300000002333300000002213300000000003300000000003300000000003300000000003300000000003300000000003300000000003300000002333333200002333333200",
    2: "001233310000023322332000011000133000000000033000000000033000000000232000000001331000000013320000000033200000000232000000002330000000013332222200013333333200",
    3: "000123331000002332233200001100013300000000003300000000013200000022332000000023333000000000023200000000003300000000003300002100023300013332333100001233321000",
    4: "000000023000000000233000000001333000000003333000000023133000000132033000000330033000002310033000013322233220013333333320000000033000000000033000000000023000",
    5: "002333333100003322222100003300000000003300000000003300000000003323321000003332333100002200023300000000003300000000003300002100023200013332333100001233321000",
    6: "000123321000001333233200003310001000023200000000023100000000033123321000033232333100033310023200033200013300023200013300013310023200002332333000000123320000",
    7: "023333333100022222233100000000133000000000232000000001330000000002320000000013310000000023200000000133100000000232000000001331000000002320000000002310000000",
    8: "001233321000013332333100033200023300033100013300023200023200002332333000002333332000023210123200033100013300033100013300023200023200013332333100001233321000",
    FLAG: "000000000000000132000000000133310000000133333100000133333310000133332100000133310000000131000000000130000000000130000000011231100000023333310000000000000000",
    MINE: "000000000000000002200000002002200200003333333300001312333100012202333210233333333332012333333210001333333100003333333300002002200200000002200000000000000000",
    WRONG: "000000000000000000000000003200002300023320023320002332233200000233332000000033330000000233332000002332233200023320023320003200002300000000000000000000000000",
}
SMALL_SIGNS = {
    1: "0000000000000131000000233200000010320000000032000000003200000000320000001132100000333331000000000000",
    2: "0000000000001233200000211131000000003100000001300000001310000001320000001320000000233332000000000000",
    3: "0000000000001233200000211131000000013100000233200000000131000000003100012112310000233310000000000000",
    4: "0000000000000003100000002320000002232000001303200001310320000233333200000003200000000210000000000000",
    5: "0000000000003333310000320000000032000000003333100000211231000000003100012112310000233310000000000000",
    6: "0000000000000123320000131112000022232000003311320000330023000023002300001311320000023320000000000000",
    7: "0000000000013333310000000131000000032000000013100000003200000002300000001320000000130000000000000000",
    8: "0000000000001233210000321123000022002200000333300000231132000032002300002311320000023320000000000000",
    FLAG: "0002100000000332100000033332000003333320000333210000033100000003100000000310000002232200000222220000",
    MINE: "0000110000001022010001323323100021233200123223332112333333210023333200013233231000102201000000110000",
    WRONG: "0000000000012000021002320023200023223200000233200000023320000023223200023200232001200002100000000000",
}


def mix(a, b, part):
    # A color between two others, with a part from 0 to 3
    color = 0
    for shift in (16, 8, 0):
        color |= ((a >> shift & 255) * (3 - part) + (b >> shift & 255) * part) // 3 << shift
    return color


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
                row = "l" + "0" * (size - 3) + "d."
        else:
            row = "." * size if y == size - 1 else "0" * (size - 1) + "."
        rows.append(row)
    signs, width, height = (BIG_SIGNS, 12, 13) if size >= 20 else (SMALL_SIGNS, 10, 10)
    if kind in signs:
        left = (size - 1 - width) // 2
        top = (size - height) // 2
        for y in range(height):
            row = rows[top + y]
            rows[top + y] = row[:left] + signs[kind][y * width:(y + 1) * width] + row[left + width:]
    color = NUMBERS[kind] if kind < CLOSED else {CLOSED: 0, FLAG: 0xFFBE3C, MINE: 0xFF5A46, WRONG: 0xFF5A46}[kind]
    background = CLOSED_COLOR if is_raised else OPEN_COLOR
    colors = {"l": 0x6E7DBE, "d": 0x323C69}
    for part in range(4):
        colors[str(part)] = mix(background, color, part)
    return Image(rows, colors)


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
