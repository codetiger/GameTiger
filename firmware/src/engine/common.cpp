#include "engine/common.h"

#include <malloc.h>
#include <unistd.h>

#include "pico/time.h"

extern char __StackLimit; // End of the heap, set by the linker

Color BLACKCOLOR = Color((uint16_t)0x0);
Color WHITECOLOR = Color((uint16_t)0xffff);
Color REDCOLOR = Color(255, 0, 0);
Color GREENCOLOR = Color(0, 255, 0);

timetype getTime() {
    timetype now;
    now = to_ms_since_boot(get_absolute_time());
    // printf("Time: %d\n", now);
    return now;
}

uint16_t getTimeDiffMS(timetype start) {
    timetype end = getTime();
    uint16_t timeDiffMS = 0;
    timeDiffMS = (end - start);
    // printf("Time diff: %d\n", timeDiffMS);
    return timeDiffMS;
}

size_t getFreeMemory() {
    // malloc does not join the free block at the end of its heap with memory it
    // has not claimed yet, so hand that block back first. It claims memory in
    // steps of up to 4 KB.
    malloc_trim(0);
    int32_t free = (&__StackLimit - (char*)sbrk(0)) - 4096 - 32;
    return free > 0 ? free : 0;
}
