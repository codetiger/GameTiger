class Player(Blocks):
    # Finds the best place for each piece, and moves it there step by step
    def new_piece(self, kind):
        super().new_piece(kind)
        self.wait = 260
        self.goal = None

    def find_goal(self):
        best = None
        cells = self.cells
        for turns in range(4):
            for x in range(-2, COLUMNS):
                if not self.fits(cells, x, 0):
                    continue
                y = 0
                while self.fits(cells, x, y + 1):
                    y += 1
                value = -3 * turns
                for cx, cy in cells:
                    value += 3 * (y + cy)
                    below = x + cx + (y + cy + 1) * COLUMNS
                    if (cx, cy + 1) not in cells and y + cy + 1 < ROWS and not self.board[below]:
                        value -= 30
                    if x + cx in (0, COLUMNS - 1) or self.board[x + cx - 1 + (y + cy) * COLUMNS]:
                        value += 2
                if best is None or value > best[0]:
                    best = (value, cells, x)
            cells = turn(cells, self.size)
        return best[1:] if best else (self.cells, self.x)

    def on_update(self, ms):
        super().on_update(ms)
        self.wait -= ms
        if self.wait > 0 or not self.kind or not self.is_playing():
            return
        if not self.goal:
            self.goal = self.find_goal()
        self.wait = 75
        cells, x = self.goal
        if self.cells != cells:
            self.on_key(KEY_A)
        elif self.x != x:
            self.on_key(KEY_LEFT if self.x > x else KEY_RIGHT)
        else:
            self.on_key(KEY_UP)


run(Player)
