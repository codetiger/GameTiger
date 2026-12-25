// The games in Python that are built into the console, from the folder "python". See
// scripts.h and CMakeLists.txt.

.macro script name, file
    .global \name
    .global \name\()End
\name:
    .incbin "\file"
\name\()End:
.endm

.section .rodata.scripts, "a"
script blocksScript, "blocks.py"
script gardenSnakeScript, "garden_snake.py"
script minesweeperScript, "minesweeper.py"
script slide2048Script, "2048.py"
script ticTacToeScript, "tic_tac_toe.py"
