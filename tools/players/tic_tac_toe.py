class Player(TicTacToe):
    # Moves to the best cell step by step
    def on_update(self, ms):
        super().on_update(ms)
        if self.turn != 1 or self.is_over or self.turn_ms < 420 or not self.is_playing():
            return
        goal = best_move(self.board, 1)
        self.turn_ms = 270
        if self.selected % 3 != goal % 3:
            self.on_key(KEY_LEFT if self.selected % 3 > goal % 3 else KEY_RIGHT)
        elif self.selected != goal:
            self.on_key(KEY_UP if self.selected > goal else KEY_DOWN)
        else:
            self.on_key(KEY_A)


run(Player)
