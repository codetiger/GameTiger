/* The slot for games, see applink.h of the firmware. Without its last block, which
   says what is in the slot. */
FLASH(rx) : ORIGIN = 0x10200000, LENGTH = 4864K - 64K
