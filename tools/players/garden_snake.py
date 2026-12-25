class Player(GardenSnake):
    # Goes towards the fruit, and looks for the shortest way around obstacles
    def leave(self, ms):
        goal = self.special or self.apple
        start = self.last
        came = {start: None}
        cells = [start]
        for cell in cells:      # Grows while it goes on
            if cell == goal:
                break
            for dx, dy in MOVES.values():
                x, y = cell[0] + dx, cell[1] + dy
                if (0 <= x < COLUMNS and 0 <= y < ROWS and (x, y) not in came
                        and self.board[x + y * COLUMNS] < BUSH):
                    came[(x, y)] = cell
                    cells.append((x, y))
        cell = goal if goal in came else cells[-1]
        while came[cell] and came[cell] != start:
            cell = came[cell]
        move = (cell[0] - start[0], cell[1] - start[1])
        if move != (0, 0) and move != (-self.move[0], -self.move[1]):
            self.turns = [move]
        super().leave(ms)


run(Player)
