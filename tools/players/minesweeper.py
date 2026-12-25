class Player(Minesweeper):
    # Knows where the mines are, but only goes to cells next to open ones
    def on_start(self):
        super().on_start()
        self.wait = 500

    def is_next(self, index):
        if self.shown[index] != CLOSED or self.is_open[index]:
            return False
        return self.near is None or any(self.shown[i] < CLOSED for i in self.around(index))

    def on_update(self, ms):
        super().on_update(ms)
        self.wait -= ms
        if self.wait > 0 or self.ending or not self.is_playing():
            return
        here = self.x + self.y * self.columns
        goal = None
        for i in range(len(self.shown)):
            if self.is_next(i) and (goal is None or self.distance(here, i) < self.distance(here, goal)):
                goal = i
        if self.near is None:
            goal = here
        if goal is None:
            return
        x = goal % self.columns
        y = goal // self.columns
        self.wait = 85
        if self.x != x:
            self.on_key(KEY_LEFT if self.x > x else KEY_RIGHT)
        elif self.y != y:
            self.on_key(KEY_UP if self.y > y else KEY_DOWN)
        else:
            self.on_key(KEY_B if goal in self.mines else KEY_A)
            self.wait = 180


run(Player)
