#include "drivers/program.h"

#include "hardware/structs/nvic.h"
#include "hardware/structs/scb.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/watchdog.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"

#include "engine/applink.h"

// The program sets up the chip on its own. A restart brings all of it back to the
// state that the start code expects.
void startProgram(int volume, uint32_t fileId) {
    watchdog_hw->scratch[0] = APP_NOTE_START;
    watchdog_hw->scratch[1] = volume;
    watchdog_hw->scratch[2] = fileId;
    watchdog_reboot(0, 0, 0);
    while(true)
        tight_loop_contents();
}

static void __attribute__((noreturn)) jumpToProgram() {
    const uint32_t *vectors = (const uint32_t*)(APP_ADDRESS + APP_HEADER_SIZE);
    save_and_disable_interrupts();
    nvic_hw->icer = 0xffffffff;
    nvic_hw->icpr = 0xffffffff;
    systick_hw->csr = 0;
    scb_hw->vtor = (uintptr_t)vectors;
    asm volatile(
        "msr msp, %0\n"
        "cpsie i\n" // The start code of the SDK expects this
        "bx %1\n"
        : : "r"(vectors[0]), "r"(vectors[1]));
    __builtin_unreachable();
}

bool handleProgramNote() {
    const uint32_t note = watchdog_hw->scratch[0];
    watchdog_hw->scratch[0] = 0; // Another restart leads to the menu
    // The checksum was compared before the restart
    if(note == APP_NOTE_START && ((const AppHeader*)APP_ADDRESS)->magic == APP_MAGIC)
        jumpToProgram();
    return note == APP_NOTE_RETURNED;
}
