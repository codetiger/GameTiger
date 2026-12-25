# Levels: Stage 1, Stage 2, Stage 3, Stage 4, Stage 5
# Ninja Frog: run and jump through five stages, and collect all fruits. Jump again in the
# air or off a wall, and land on enemies. An example with physics, a map that is larger
# than the screen, and pictures. See docs/python_api.md.
from gametiger import *

# How to draw a stage:
#   #  ground        =  platform      B  block       ^  spikes     T  trampoline
#   @  start         C  checkpoint    G  goal        f  fruit
#   m  mushroom      c  chicken       b  bunny       r  rhino
STAGES = (
    ("Meadow", """





                                                         ffff             ffff
                                                         ====            f    f
                                              fff                                     fff
                  ff   fff   ffff            f   f  ffff               ff             BBB        fff
                 f  f f   f  ====                   ====             #####                      f   f
         ff                                 m                     ff #####
        f  f                           #######                  ##########          m       m
  @             #######          m     #######         m      C ##########     ##################     fff   G
#######################   ####################    ########################     ##################   ############
#######################   ####################    ########################     ##################   ############"""),
    ("Autumn hills", """



                                                              fff
                                                             f   f

                                                                                          fff
                                          fff                                            f   f
                     ff       ffff       f   f  fffff         ####     ffff                       ff
                    f  f     f    f             =====         ####     ====    ==                f  f
          ff                                                  ####                    m
         f  f ####                   c                        ####                 ########
  @           ####   ^^   m       ########       ^^^   C     T#### ff^    c        ########       ^^  fffc      G
##############################    ########    ################################     ########    ####################
##############################    ########    ################################     ########    ####################"""),
    ("Old cave", """







                                     ffff
                                     BBBB
                               fffff
                               =====
                         ffff                                  fffff
             ffff        ====                                  =====     fff   ffff
            f    f                            fff                       ####   ====    ffff
                    ffff                      ###         ffff          ####          f    f
                    ====     ff               ###        f    f         ####                      ff
               ###          f  f              ###                  c  ^^####            ==       f  f
               ###                            ###             ##############    ^  b
            ######                  m  ^^  T  ###   C  b      ########################        ^ m      G
  @     ff  ######^^     b      ##########################    ########################     ################
############################    ##########################    ########################     ################
############################    ##########################    ########################     ################"""),
    ("Pink cliffs", """





                                                                    fff
                                                                   f   f
                                                  fffff                   fff           ffff
                                                 f     f                 f   f          ====         ff
                         fffff                                ==      c                             f  f
            fffff       f     f    fffff                          ######          fffff                  ff
           f     f                 =====        ff      C  ff     ######          =====          f      f  f
                     m                          ##     ######     ######                         ##
                 ########                       ##     ######     ######                         ##         b     G
  @              ########        ^        r  ff ##     ######     ######        ^^           r  T##    ##############
############     ########     ####################     ######     ######     ######################    ##############
############     ########     ####################     ######     ######     ######################    ##############
############     ########     ####################     ######     ######     ######################    ##############"""),
    ("Forest tower", """











                            ffff
                            ====                                           ff
                        fff                                                ###
                        BBB                                                ###
                                 ffff                                      ###
                                 ====                           ffff    bf ###  fffff     ffff     fff
                      ffff              fff           fff      f==  f#########  =====    f    f   f   f
                     f    f ffff        ###          f   f           #########
          ffff              ====        ###                          #########                   c
         f    f                         ###                  m       #########                ######
                  b                     ###           ==  ######     #########    ^    r      ######
              ########                  ###               ######     #####################    ######       ^^ fffr    G
  @           ########        ^^    r   ###     c  C      ######     #####################    ######    ################
##########    ########    ###########################     ######     #####################    ######    ################
##########    ########    ###########################     ######     #####################    ######    ################"""),
)

SIZE = 16           # Of a cell
RUN = 125           # Pixels per second
JUMP = 300
DOUBLE_JUMP = 270
GRAVITY = 900
BOUNCE = 470
START_HEARTS = 3
MOST_HEARTS = 5
FRUITS_FOR_HEART = 30

# Numbers in the picture "terrain", counting from 1: the ground of each stage, and others
GROUNDS = (6, 63, 1, 120, 115)
PLATFORM = 34
BLOCK = 87

IDLE = Sheet("idle")
RUNNING = Sheet("run")
JUMPING = Sheet("jump")
DOUBLE_JUMPING = Sheet("double_jump")
FALLING = Sheet("fall")
HURT = Sheet("hit")
FRUIT = Sheet("fruit")
SKY = Sheet("sky")
TERRAIN = Sheet("terrain")

# The pictures of an enemy, its size, where it is in its pictures, and its points
ENEMIES = {
    "m": ("mushroom", 24, 18, 4, 14, 20),
    "c": ("chicken", 20, 28, 6, 6, 30),
    "b": ("bunny", 22, 30, 6, 14, 40),
    "r": ("rino", 38, 26, 7, 8, 50),
}

HEART = Image((
    ".oo...oo.",
    "orro.orro",
    "orwrorrro",
    "orrrrrrro",
    ".orrrrro.",
    "..orrro..",
    "...oro...",
    "....o....",
), {"o": 0x401020, "r": 0xF04050, "w": 0xFFFFFF})
NO_HEART = Image((
    ".oo...oo.",
    "o..o.o..o",
    "o...o...o",
    "o.......o",
    ".o.....o.",
    "..o...o..",
    "...o.o...",
    "....o....",
), {"o": 0x401020})
SPIKES = Image((
    "...o.......o....",
    "...o.......o....",
    "..owo.....owo...",
    "..owo.....owo...",
    ".owwgo...owwgo..",
    ".owwgo...owwgo..",
    "owwwggo.owwwggo.",
    "owwwggooowwwggoo",
), {"o": 0x202030, "w": 0xE8E8F0, "g": 0x9098A8})
SPRING = Image((
    "oooooooooooooooo",
    "orrrrrrrrrrrrrro",
    "oooooooooooooooo",
    "...oggo..oggo...",
    "....oggooggo....",
    "...oggo..oggo...",
    "oooooooooooooooo",
    "obbbbbbbbbbbbbbo",
), {"o": 0x202030, "r": 0xF04050, "g": 0x9098A8, "b": 0x8A5A30})
FLAG = (
    ".oo.............",
    ".owoooooo.......",
    ".owcccccooooo...",
    ".owccccccccco...",
    ".owccccccccco...",
    ".owccccccccco...",
    ".owcccccooooo...",
    ".owoooooo.......",
    ".owo............",
    ".owo............",
    ".owo............",
    ".owo............",
    ".owo............",
    ".owo............",
    "oowoo...........",
    "obbbo...........",
)
OLD_FLAG = Image(FLAG, {"o": 0x202030, "w": 0xE8E8F0, "c": 0x9098A8, "b": 0x8A5A30})
NEW_FLAG = Image(FLAG, {"o": 0x202030, "w": 0xE8E8F0, "c": 0x40D060, "b": 0x8A5A30})
FLAG = None
CUP = Image((
    "...oooooooooo...",
    "oooyyyyyyyyyyooo",
    "oyoywyyyyyyyyoyo",
    "oyoywyyyyyydyoyo",
    "oyoywyyyyyydyoyo",
    ".oyywyyyyyydyyo.",
    "..ooyyyyyyydoo..",
    "...oyyyyyyydo...",
    "....oyyyyydo....",
    ".....oyyydo.....",
    "......oydo......",
    "......oydo......",
    ".....oyyydo.....",
    "...oooooooooo...",
    "...obbbbbbbbo...",
    "...oooooooooo...",
), {"o": 0x202030, "y": 0xFFC830, "w": 0xFFF8D0, "d": 0xD08818, "b": 0x8A5A30})


class Enemy:
    def __init__(self, letter, column, row):
        name, width, height, self.left, self.top, self.points = ENEMIES[letter]
        self.kind = letter
        self.idle = Sheet(name)
        self.run = Sheet(name + "_run")
        self.hit = Sheet(name + "_hit")
        self.body = Body(column * SIZE + (SIZE - width) / 2, (row + 1) * SIZE - height, width, height)
        self.body.gravity = GRAVITY
        self.direction = -1
        self.time = 0
        self.wait = 0       # Time until it does something again
        self.active = False
        self.dead = False

    # Whether there is ground this far in front of it
    def has_ground(self, distance):
        body = self.body
        x = body.x + body.width + distance if self.direction > 0 else body.x - distance
        return self.world.is_solid(x, body.y + body.height + 4)

    # Returns False when it is gone
    def update(self, game, ms):
        body = self.body
        self.time += ms
        if self.dead:
            body.vy += GRAVITY * ms / 1000
            body.x += body.vx * ms / 1000
            body.y += body.vy * ms / 1000
            return self.time < 700
        self.world = game.world
        self.wait = max(self.wait - ms, 0)
        distance = game.body.x + 9 - body.x - body.width / 2
        level = abs(game.body.y + 24 - body.y - body.height) < 40
        kind = self.kind
        if kind == "m":
            if body.on_wall or (body.on_ground and not self.has_ground(0)):
                self.direction = -self.direction
            body.vx = self.direction * 35
        elif kind == "c":
            self.active = level and abs(distance) < 130 and not self.wait
            if self.active:
                self.direction = 1 if distance > 0 else -1
                if not self.has_ground(0) or abs(distance) < 4:
                    self.active = False
            body.vx = self.direction * 95 if self.active else 0
        elif kind == "b":
            if body.on_ground:
                body.vx = 0
                if self.active: # Has just landed
                    self.active = False
                    self.wait = 900
                elif not self.wait:
                    self.active = True
                    self.direction = 1 if distance > 0 else -1
                    if not self.has_ground(24):
                        self.direction = -self.direction
                    body.vy = -300
                    if self.has_ground(24):
                        body.vx = self.direction * 65
        elif self.active:
            body.vx = self.direction * 170
            if body.on_wall:
                self.active = False
                self.wait = 1500
                body.vx = 0
                body.vy = -120
                game.shake(3, 200)
                play_sound(SOUND_DROP)
            elif body.on_ground and not self.has_ground(4):
                self.active = False
                self.wait = 700
                body.vx = 0
        elif level and abs(distance) < 170 and not self.wait:
            self.active = True
            self.direction = 1 if distance > 0 else -1
            if not self.has_ground(4):
                self.active = False
        game.world.move(body, ms)
        return body.y < game.height

    def die(self, direction):
        self.dead = True
        self.time = 0
        self.body.vx = direction * 40
        self.body.vy = -170

    def draw(self, screen, x, y):
        body = self.body
        if self.dead:
            sheet = self.hit
        elif self.kind == "r" and self.wait > 700:
            sheet = self.hit
        else:
            sheet = self.run if self.active or self.kind == "m" else self.idle
        screen.sprite(sheet, self.time // 50, body.x - self.left - x, body.y - self.top - y, self.direction > 0)


# The game is in three parts that build on each other, as the console reads one class
# after the other. That takes less memory than a single large one. This one sets up the
# stages and draws them.
class Stage(Game):
    def open_stage(self):
        # The old stage has to go first, as there is not enough memory for both
        self.enemies = self.things = self.cells = self.world = None
        self.name, text = STAGES[self.stage]
        rows = text.split("\n")[1:]
        self.columns = max(len(row) for row in rows)
        self.width = self.columns * SIZE
        self.height = len(rows) * SIZE
        self.enemies = []
        # Things that do not move are in groups of 8 columns, to find the near ones quickly
        self.things = [[] for i in range(self.columns // 8 + 1)]
        self.cells = bytearray(self.columns * len(rows))
        ground = GROUNDS[self.stage]
        for y in range(len(rows)):
            row = rows[y]
            above = rows[y - 1] if y > 0 else row
            below = rows[y + 1] if y < len(rows) - 1 else row
            for x in range(len(row)):
                letter = row[x]
                if letter == "#":
                    # The pictures of the ground have edges on all sides
                    cell = ground + 1
                    if x > 0 and row[x - 1] != "#":
                        cell -= 1
                    elif row[x + 1:x + 2] != "#" and x < self.columns - 1:
                        cell += 1
                    if above[x:x + 1] == "#":
                        cell += 19 if below[x:x + 1] == "#" else 38
                    self.cells[y * self.columns + x] = cell
                elif letter == "=":
                    self.cells[y * self.columns + x] = PLATFORM + (row[x - 1] == "=") + (row[x - 1] == "=" and row[x + 1:x + 2] != "=")
                elif letter == "B":
                    self.cells[y * self.columns + x] = BLOCK
                elif letter == "@":
                    self.home = (x * SIZE, y * SIZE - 8)
                elif letter in ENEMIES:
                    self.enemies.append(Enemy(letter, x, y))
                elif letter != " ":
                    self.things[x // 8].append((letter, x * SIZE, y * SIZE))
        self.world = World(self.cells, self.columns, SIZE, (PLATFORM, PLATFORM + 1, PLATFORM + 2))
        self.time = 0       # In this stage
        self.won_ms = 0     # Since the goal was reached
        self.dying_ms = 0   # Since the last heart was lost
        self.flag = None    # The checkpoint
        self.spring_ms = 0  # Since the last trampoline
        self.bonus = 0
        self.flip = False
        self.appear()
        self.camera_x = self.find_camera(self.body.x - 150, self.width - WIDTH)
        self.camera_y = self.find_camera(self.body.y - 130, self.height - HEIGHT)

    def find_camera(self, position, most):
        return max(0, min(position, most))

    def on_draw(self, screen):
        x = int(self.camera_x)
        y = int(self.camera_y)
        screen.background(SKY, self.stage, -(x // 2), self.time // 60 - y // 2)
        screen.tiles(TERRAIN, self.cells, self.columns, -x, -y)
        frame = self.time // 50
        fruit = self.stage * 17 + frame % 17
        for group in self.things[x // 128:(x + WIDTH + 16) // 128 + 1]:
            for letter, left, top in group:
                left -= x
                top -= y
                if letter == "f":
                    screen.sprite(FRUIT, fruit, left - 8, top - 8)
                elif letter == "^":
                    screen.image(SPIKES, left, top + 8)
                elif letter == "T":
                    screen.image(SPRING, left, top + (12 if self.spring_ms > 500 else 8))
                elif letter == "C":
                    screen.image(NEW_FLAG if self.flag == left + x else OLD_FLAG, left, top)
                else:
                    screen.image(CUP, left, top)
        for enemy in self.enemies:
            if -60 < enemy.body.x - x < WIDTH + 10:
                enemy.draw(screen, x, y)
        self.draw_frog(screen, frame, x, y)

        for i in range(max(START_HEARTS, self.hearts)):
            screen.image(HEART if i < self.hearts else NO_HEART, 8 + i * 12, 8)
        screen.sprite(FRUIT, self.stage * 17, 72, -4)
        screen.text(self.fruits, 98, 5)
        screen.text(self.score, 150, 5)
        if self.won_ms:
            screen.text_center("Stage " + str(self.stage + 1) + " done", 70, 2)
            screen.text_center("Bonus " + str(self.bonus), 106)
        elif self.time < 2200:
            screen.text_center(self.name, 60, 2)

    def draw_frog(self, screen, frame, x, y):
        body = self.body
        if self.safe_ms and not self.dying_ms and self.time // 70 % 2 and self.time > 1200:
            return # Blinks
        if self.dying_ms or self.safe_ms > 1200 and self.stun_ms:
            sheet = HURT
        elif self.is_double and body.vy < 100:
            sheet = DOUBLE_JUMPING
        elif body.on_ground or self.ground_ms > 60:
            sheet = RUNNING if self.way and not body.on_wall and not self.won_ms else IDLE
        else:
            sheet = JUMPING if body.vy < 0 else FALLING
        screen.sprite(sheet, frame, body.x - 7 - x, body.y - 8 - y, self.flip)


# What the frog does
class Frog(Stage):
    def appear(self):
        self.body = Body(self.home[0], self.home[1], 18, 24)
        self.body.gravity = GRAVITY
        self.ground_ms = 0  # For a jump just after leaving the ground
        self.wall_ms = 0    # The same for walls
        self.wall = 0
        self.wish_ms = 0    # For a jump key that was pressed a bit too early
        self.can_double = True
        self.is_double = False
        self.stun_ms = 0    # Cannot be controlled
        self.safe_ms = 1200 # Cannot be hurt

    def on_key(self, key):
        if key == KEY_UP or key == KEY_A or key == KEY_B:
            self.wish_ms = 130

    def on_key_released(self, key):
        # A short press makes a low jump
        if (key == KEY_UP or key == KEY_A or key == KEY_B) and self.body.vy < -110 and not self.spring_ms and not self.stun_ms:
            self.body.vy = -110

    def move(self, ms):
        body = self.body
        self.wish_ms = max(self.wish_ms - ms, 0)
        self.stun_ms = max(self.stun_ms - ms, 0)
        self.safe_ms = max(self.safe_ms - ms, 0)
        self.spring_ms = max(self.spring_ms - ms, 0)
        way = 0
        if not self.stun_ms:
            way = self.is_held(KEY_RIGHT) - self.is_held(KEY_LEFT)
            if way:
                self.flip = way < 0
            # Slower changes in the air
            change = ms * (0.9 if body.on_ground else 0.6)
            wanted = way * RUN
            if body.vx < wanted:
                body.vx = min(body.vx + change, wanted)
            else:
                body.vx = max(body.vx - change, wanted)
        self.way = way

        self.ground_ms = 100 if body.on_ground else max(self.ground_ms - ms, 0)
        if body.on_ground:
            self.can_double = True
            self.is_double = False
        self.wall_ms = max(self.wall_ms - ms, 0)
        if body.on_wall and not body.on_ground:
            self.wall = body.on_wall
            self.wall_ms = 100
            if body.vy > 60 and way == self.wall:
                body.vy = 60 # Slides down slowly
        if self.wish_ms and not self.stun_ms:
            self.jump()
        body.vy = min(body.vy, 380)
        body.drop = self.is_held(KEY_DOWN)
        self.world.move(body, ms)

    def jump(self):
        body = self.body
        if self.ground_ms:
            body.vy = -JUMP
        elif self.wall_ms:
            body.vy = -JUMP
            body.vx = -self.wall * 170
            self.flip = self.wall > 0
            self.stun_ms = 120
            self.can_double = True
        elif self.can_double:
            body.vy = -DOUBLE_JUMP
            self.can_double = False
            self.is_double = True
            self.burst(body.x + 9 - self.camera_x, body.y + 24 - self.camera_y, 0xFFFFFF, 5, 40)
        else:
            return
        self.ground_ms = self.wall_ms = self.wish_ms = self.spring_ms = 0
        play_sound(SOUND_JUMP)

    def lose_heart(self):
        self.hearts -= 1
        self.shake()
        if self.hearts <= 0:
            self.dying_ms = 1
            self.body.vy = -280
        play_sound(SOUND_HIT)

    def hurt(self, direction):
        if self.safe_ms or self.dying_ms:
            return
        self.lose_heart()
        if self.hearts:
            self.stun_ms = 300
            self.safe_ms = 1500
            self.body.vx = direction * 110
            self.body.vy = -190


class NinjaFrog(Frog):
    def on_start(self):
        self.hearts = START_HEARTS
        self.fruits = 0
        self.stage = self.level - 1
        self.open_stage()
        self.wait_for_start()
        self.set_music("Frog:d=8,o=5,b=150:c,e,g,e,a,g,e,c,d,f,a,f,g,e,d,p,c,e,g,e,a,g,c6,a,g,f,e,d,4c,4p",
                       "Frog:d=4,o=3,b=150:c,g,a,g,d,a,g,g,c,g,a,g,f,g,c,g")

    def on_update(self, ms):
        ms = min(ms, 40)
        self.time += ms
        if self.dying_ms:
            self.dying_ms += ms
            self.body.vy += GRAVITY * ms / 1000
            self.body.y += self.body.vy * ms / 1000
            if self.dying_ms > 1100:
                self.game_over()
            return
        if self.won_ms:
            self.celebrate(ms)
            return
        self.move(ms)
        self.touch_things()
        self.update_enemies(ms)
        body = self.body
        if body.y > self.height + 20 and not self.dying_ms:
            self.lose_heart()
            if self.hearts:
                self.appear()
        part = min(ms * 0.008, 1)
        look = -25 if self.flip else 25
        self.camera_x = self.find_camera(lerp(self.camera_x, body.x - 150 + look, part), self.width - WIDTH)
        self.camera_y = self.find_camera(lerp(self.camera_y, body.y - 125, part), self.height - HEIGHT)

    # Fruits, spikes and all others that do not move
    def touch_things(self):
        body = self.body
        x = body.x
        y = body.y
        first = int(x - 20) // 128
        for group in self.things[max(first, 0):int(x + 20) // 128 + 1]:
            for thing in group:
                letter, left, top = thing
                if not (left - 14 < x < left + 12 and top - 20 < y < top + 14):
                    continue
                if letter == "f":
                    group.remove(thing)
                    self.fruits += 1
                    self.score += 10
                    self.burst(left + 8 - self.camera_x, top + 8 - self.camera_y, 0xFFF0A0, 6, 60)
                    if self.fruits % FRUITS_FOR_HEART == 0 and self.hearts < MOST_HEARTS:
                        self.hearts += 1
                        play_sound(SOUND_BONUS)
                    else:
                        play_sound(SOUND_PICKUP)
                    return # The list is shorter now, and the others can wait for the next frame
                if letter == "^":
                    if y > top - 14:
                        self.hurt(1 if x > left else -1)
                elif letter == "T":
                    if body.vy >= 0 and y > top - 18:
                        body.vy = -BOUNCE
                        self.spring_ms = 600
                        self.can_double = True
                        self.is_double = False
                        play_sound(SOUND_MOVE)
                elif letter == "C":
                    if self.flag != left:
                        self.flag = left
                        self.home = (left, top - 8)
                        self.burst(left + 8 - self.camera_x, top - self.camera_y, 0x40D060, 16)
                        play_sound(SOUND_BONUS)
                elif letter == "G" and body.on_ground:
                    self.win()
                    return

    def update_enemies(self, ms):
        body = self.body
        gone = None
        for enemy in self.enemies:
            other = enemy.body
            if abs(other.x - body.x) > 260: # Sleeps until it is near
                continue
            if not enemy.update(self, ms):
                gone = enemy
            elif not enemy.dead and not self.dying_ms and body.touches(other):
                if body.vy > 0 and body.y + 24 < other.y + 14:
                    enemy.die(-1 if self.flip else 1)
                    self.score += enemy.points
                    body.vy = -JUMP if self.is_held(KEY_A) or self.is_held(KEY_UP) or self.is_held(KEY_B) else -200
                    self.can_double = True
                    self.is_double = False
                    self.burst(other.x + other.width / 2 - self.camera_x, other.y - self.camera_y, 0xFFC830, 14)
                    play_sound(SOUND_DROP)
                else:
                    self.hurt(1 if body.x > other.x else -1)
        if gone:
            self.enemies.remove(gone)

    def win(self):
        self.won_ms = 1
        self.bonus = self.hearts * 50 + max(90 - self.time // 1000, 0) * 5
        self.score += self.bonus
        play_sound(SOUND_WIN)

    def celebrate(self, ms):
        before = self.won_ms // 300
        self.won_ms += ms
        if before != self.won_ms // 300:
            self.burst(40 + random_int(240), 30 + random_int(90), (0xFFC830, 0xF04050, 0x40D060, 0x50A0FF)[before % 4], 16)
        if self.won_ms > 2600:
            if self.stage + 1 == len(STAGES):
                self.game_won("All stages done!")
            else:
                self.stage += 1
                self.open_stage()

run(NinjaFrog)
