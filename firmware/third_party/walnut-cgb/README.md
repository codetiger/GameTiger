# Walnut-CGB

From https://github.com/Mr-PauI/Walnut-CGB, commit a42c186917516cc9c80515ceae1121600a071628.

Changes for GameTiger, each marked with `GameTiger` in `walnut_cgb.h`:

- The front-end allocates `wram` and `vram`, so that games of the original Game Boy need 16 KB instead of 48 KB.
- A game that halts until an interrupt that can not come no longer blocks forever. Only `gb_run_frame` has this fix, not `gb_run_frame_dualfetch`.
- A halt with the screen and the timer off skips at most 32767 cycles. It skipped `INT_FAST16_MAX` before, which took very long on 32 bit processors and never ended on Linux.
- Reading the sound registers uses the right masks. It read past the end of their table before.
- Games of the original Game Boy do not read tile attributes, which only exist in the memory of the Color.
- Colors have red in the lowest bits, as the display expects.
- DMA copies bytes, as copies of 32 bits read past the end of some memory areas.
- Clock registers that do not exist are ignored. Writing to them changed other memory of the emulator.
- `struct gb_s` is declared before its first use, and header-only use leaves out all of the CPU.
- Reads and writes of memory use a table with the address of each 4 KB. `gb_update_pages` fills it after each change of a bank, and the front-end calls it after setting `rom`. `__gb_read_other` and `__gb_write_other` handle all other addresses.
- `WALNUT_GB_FAST_DATA` can place the tables of `__gb_step_cpu_x` in fast memory.
- `__gb_step_cpu_x` runs instructions until an interrupt, the screen or the clock can change (`limit`), and only then updates the timers and the screen. It did that after each instruction before. `__gb_sync` brings the counts up to date when a game reads or writes the registers that depend on them.
- `__gb_draw_tiles` draws the background and window by tile instead of by pixel. Bit 7 of a pixel is the priority of the background, so `lcd_draw_line` has to mask it.
