class Player(NinjaFrog):
    # Runs to the right, and jumps over holes, spikes and enemies
    back = 0

    def is_held(self, key):
        if key == KEY_LEFT:
            return self.back > 0
        return key == KEY_RIGHT and self.back <= 0

    def on_update(self, ms):
        body = self.body
        self.back -= 1
        ahead = body.x + 34
        feet = body.y + 24
        danger = body.on_wall or not any(self.world.is_solid(ahead, feet + 8 + i * 16) for i in range(4))
        for group in self.things[int(body.x) // 128:int(body.x) // 128 + 2]:
            for letter, x, y in group:
                if letter == "^" and 0 < x - body.x < 34 and abs(y - body.y) < 20:
                    danger = True
        for enemy in self.enemies:
            if not enemy.dead and 0 < enemy.body.x - body.x < 60 and abs(enemy.body.y - body.y) < 40:
                danger = True
        if danger and (body.on_ground or body.vy > 20) and not self.wish_ms:
            self.on_key(KEY_A)
        if body.on_wall and random_int(30) == 0:
            self.back = 20 + random_int(30)
        super().on_update(ms)


run(Player)
