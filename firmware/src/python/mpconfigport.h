// Settings of MicroPython. Run tools/micropython.sh after changing them.

#include <port/mpconfigport_common.h>

#define MICROPY_CONFIG_ROM_LEVEL (MICROPY_CONFIG_ROM_LEVEL_CORE_FEATURES)
#define MICROPY_ENABLE_COMPILER (1)
#define MICROPY_ENABLE_GC (1)
#define MICROPY_ENABLE_SOURCE_LINE (1)
#define MICROPY_ENABLE_EXTERNAL_IMPORT (0)
#define MICROPY_ERROR_REPORTING (MICROPY_ERROR_REPORTING_NORMAL)
#define MICROPY_FLOAT_IMPL (MICROPY_FLOAT_IMPL_FLOAT)
#define MICROPY_PY_FSTRINGS (1)
#define MICROPY_PY_BUILTINS_ROUND_INT (1)
#define MICROPY_PY_GC (1)
#define MICROPY_PY_IO (0)
#define MICROPY_PY_SYS (0)
#define MICROPY_STACK_CHECK (1)
#define MICROPY_KBD_EXCEPTION (1)
#define MICROPY_ENABLE_SCHEDULER (1)

// Its global state is in the memory for Python (see pyStart), as the firmware has no
// fixed memory to spare
#define mp_state_ctx (*pyState)

// Lets the player stop a script that never ends
extern unsigned int pyLoopCount;
void pyPoll(void);
void mp_hal_set_interrupt_char(int character);
#define MICROPY_VM_HOOK_LOOP if((++pyLoopCount & 255) == 0) pyPoll();
