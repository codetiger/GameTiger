// The games in Python that are built into the console, from the folder "python". See
// scripts.h and CMakeLists.txt.

.macro script name, file, pictures
    .balign 4
    .global \name
    .global \name\()End
\name:
    .incbin "\file"
.ifnb \pictures // Behind a zero, as in the files of tools/pictures.py
    .byte 0
    .balign 4
    .incbin "\pictures"
.endif
\name\()End:
.endm

.section .rodata.scripts, "a"
script blocksScript, "blocks.py"
script gardenSnakeScript, "garden_snake.py"
script minesweeperScript, "minesweeper.py"
script ninjaFrogScript, "ninja_frog.py", "ninja_frog.pic"
script slide2048Script, "2048.py"
script ticTacToeScript, "tic_tac_toe.py"
