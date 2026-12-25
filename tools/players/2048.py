class Player(Slide2048):
    # Collects the large tiles in the lower left corner
    def on_update(self, ms):
        super().on_update(ms)
        if self.time < 330 or not self.is_playing():
            return
        for key in (KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_UP):
            before = self.board
            self.on_key(key)
            if self.board is not before or not self.is_playing():
                return


run(Player)
