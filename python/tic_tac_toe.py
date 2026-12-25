# Tic Tac Toe, one of the games of the console. Copy this file to the folder "python"
# of the card to change it. See docs/python_api.md.
# Levels: Easy, Normal, Hard, 2 players
from math import sin, cos, pi
from gametiger import *

ROUNDS = 5
CELL = 74
LEFT = 9
TOP = 9
TWO_PLAYERS = 4
# How many of 100 moves the computer does not think about
MISTAKES = (45, 15, 3)

BACKGROUND = 0x141A30
PANEL = 0x202848
SELECTED = 0x46548C
DIM = 0x8C96BE

# You are 1, and the computer or the second player is 2
COLORS = (0, 0x46BEFF, 0xFF7850)

ROWS = ((0, 1, 2), (3, 4, 5), (6, 7, 8), (0, 3, 6), (1, 4, 7), (2, 5, 8), (0, 4, 8), (2, 4, 6))
# The best cells come first
ORDER = (4, 0, 2, 6, 8, 1, 3, 5, 7)

DRAW_MS = 260
THINK_MS = 550
SHOW_MS = 1500


def dot(size, color):
    rows = []
    for y in range(size):
        rows.append("".join("#" if (2 * x - size + 1) ** 2 + (2 * y - size + 1) ** 2 <= size * size else "."
                            for x in range(size)))
    return Image(rows, {"#": color})


# Signs are drawn with many dots, one after the other. These are their places.
CIRCLE = [(32 + 21 * sin(i * pi / 15), 32 - 21 * cos(i * pi / 15)) for i in range(31)]
CROSS = [(12 + i * 2.8, 12 + i * 2.8) for i in range(15)] + [(52 - i * 2.8, 12 + i * 2.8) for i in range(15)]
SIGNS = (None, CIRCLE, CROSS)
DOTS = (None, dot(10, COLORS[1]), dot(10, COLORS[2]))
SMALL_DOTS = (dot(12, PANEL), dot(12, COLORS[1]), dot(12, COLORS[2]), dot(12, DIM))
LINE_DOT = dot(8, 0xFFFFFF)


def find_row(board, player):
    # Three in a row
    for row in ROWS:
        if board[row[0]] == board[row[1]] == board[row[2]] == player:
            return row
    return None


def find_wins(board, player):
    # The cells where a player would win at once
    wins = set()
    for row in ROWS:
        cells = [board[i] for i in row]
        if cells.count(player) == 2 and 0 in cells:
            wins.add(row[cells.index(0)])
    return wins


def is_safe(board, cell, player):
    # Whether the other player cannot force a win after this move
    other = 3 - player
    board = list(board)
    board[cell] = player
    wins = find_wins(board, player)
    # The other player has to stop a win, or is free to choose
    for answer in wins or [i for i in range(9) if not board[i]]:
        board[answer] = other
        if len(find_wins(board, other)) > 1 and not find_wins(board, player):
            return False
        board[answer] = 0
    return True


def best_move(board, player):
    for wins in (find_wins(board, player), find_wins(board, 3 - player)):
        if wins:
            return wins.pop()
    free = [i for i in ORDER if not board[i]]
    # A move that wins in two places, then one that does not lose
    for cell in free:
        board[cell] = player
        count = len(find_wins(board, player))
        board[cell] = 0
        if count > 1:
            return cell
    for cell in free:
        if is_safe(board, cell, player):
            return cell
    return free[0]


class TicTacToe(Game):
    def on_start(self):
        self.results = []       # Who won each round, or 3 for nobody
        self.starter = 1 + random_int(2)
        self.selected = 4
        self.time = 0
        self.new_round()
        self.wait_for_start()

    def new_round(self):
        self.board = [0] * 9
        self.times = [0] * 9    # When each sign was drawn
        self.turn = self.starter
        self.turn_ms = 0
        self.row = None
        self.is_over = False

    def is_computer(self):
        return self.turn == 2 and self.level != TWO_PLAYERS

    def play(self, cell):
        self.board[cell] = self.turn
        self.times[cell] = self.time
        self.turn_ms = 0
        play_sound(SOUND_MOVE if self.turn == 1 else SOUND_DROP)
        self.row = find_row(self.board, self.turn)
        if self.row:
            self.end_round(self.turn)
        elif 0 not in self.board:
            self.end_round(3)
        else:
            self.turn = 3 - self.turn

    def end_round(self, result):
        self.is_over = True
        self.results.append(result)
        self.starter = 3 - self.starter
        if self.level != TWO_PLAYERS:
            # Harder levels give more
            self.score += self.level * (0, 3, 0, 1)[result]
        if self.row:
            is_good = result == 1 or self.level == TWO_PLAYERS
            play_sound(SOUND_BONUS if is_good else SOUND_HIT)
            if not is_good:
                self.shake(3, 250)
            for i in self.row:
                self.burst(LEFT + (i % 3) * CELL + CELL // 2, TOP + (i // 3) * CELL + CELL // 2, COLORS[result], 12, 110)

    def end_match(self):
        mine = self.results.count(1)
        others = self.results.count(2)
        count = " %d : %d" % (mine, others)
        if self.level == TWO_PLAYERS:
            if mine == others:
                self.game_won("Draw" + count)
            else:
                self.game_won(("Blue wins" if mine > others else "Orange wins") + count)
        elif mine > others:
            self.game_won("You won" + count)
        else:
            self.game_over(("Draw" if mine == others else "You lost") + count)

    def on_update(self, ms):
        self.time += ms
        self.turn_ms += ms
        if self.is_over:
            if self.turn_ms >= SHOW_MS:
                if len(self.results) == ROUNDS:
                    self.end_match()
                else:
                    self.new_round()
        elif self.is_computer() and self.turn_ms >= THINK_MS:
            if random_int(100) < MISTAKES[self.level - 1]:
                free = [i for i in range(9) if not self.board[i]]
                self.play(free[random_int(len(free))])
            else:
                self.play(best_move(self.board, 2))

    def on_key(self, key):
        x = self.selected % 3
        y = self.selected // 3
        if key == KEY_LEFT:
            x = max(x - 1, 0)
        elif key == KEY_RIGHT:
            x = min(x + 1, 2)
        elif key == KEY_UP:
            y = max(y - 1, 0)
        elif key == KEY_DOWN:
            y = min(y + 1, 2)
        elif key == KEY_A and not self.is_over and not self.is_computer() and not self.board[self.selected]:
            self.play(self.selected)
        elif key == KEY_B:
            self.pause()
        self.selected = x + y * 3

    def draw_sign(self, screen, player, part, x, y):
        points = SIGNS[player]
        screen.images(DOTS[player], points[:int(len(points) * part + 0.5)], x, y)

    def on_draw(self, screen):
        screen.clear(BACKGROUND)
        for i in range(9):
            x = LEFT + i % 3 * CELL
            y = TOP + i // 3 * CELL
            is_selected = i == self.selected and not self.is_over and not self.is_computer()
            if is_selected:
                screen.round_rect(x - 3, y - 3, CELL, CELL, 11, 0xFFBE3C)
            screen.round_rect(x, y, CELL - 6, CELL - 6, 9, SELECTED if is_selected else PANEL)
            if self.board[i]:
                self.draw_sign(screen, self.board[i], min((self.time - self.times[i]) / DRAW_MS, 1), x - 3, y - 3)
        if self.row and self.turn_ms > DRAW_MS:
            # The line through all three
            first, last = self.row[0], self.row[2]
            part = ease((self.turn_ms - DRAW_MS) / 300)
            dx = (last % 3 - first % 3) * CELL * part / 24
            dy = (last // 3 - first // 3) * CELL * part / 24
            places = [(dx * i, dy * i) for i in range(25)]
            screen.images(LINE_DOT, places, LEFT + first % 3 * CELL + 30, TOP + first // 3 * CELL + 30)

        two = self.level == TWO_PLAYERS
        for player, name, y in ((1, "Blue" if two else "You", 34), (2, "Orange" if two else "Computer", 78)):
            is_turn = self.turn == player and not self.is_over
            if is_turn:
                screen.round_rect(236, y - 4, 80, 40, 7, PANEL)
            screen.text(name, 242, y - 3, font=SMALL, color=0xFFFFFF if is_turn else DIM)
            screen.text(self.results.count(player), 242, y + 11, font=NORMAL, color=COLORS[player])
        for i in range(ROUNDS):
            result = self.results[i] if i < len(self.results) else 0
            screen.image(SMALL_DOTS[result], 238 + i * 15, 134)
        screen.text("Round " + str(min(len(self.results) + (not self.is_over), ROUNDS)), 242, 150, font=SMALL, color=DIM)
        if not two:
            screen.text("Points", 242, 178, font=SMALL, color=DIM)
            screen.text(self.score, 242, 193, font=NORMAL, color=0xFFFFFF)


run(TicTacToe)
