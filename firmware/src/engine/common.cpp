#include "engine/common.h"

#include <malloc.h>
#include <unistd.h>

#include "pico/stdlib.h"

extern char __StackLimit; // End of the heap, set by the linker

timetype getTime() {
    return to_ms_since_boot(get_absolute_time());
}

uint16_t getTimeDiffMS(timetype start) {
    return getTime() - start;
}

size_t getFreeMemory() {
    // malloc does not join the free block at the end of its heap with memory it
    // has not claimed yet, so hand that block back first. It claims memory in
    // steps of up to 4 KB.
    malloc_trim(0);
    int32_t free = (&__StackLimit - (char*)sbrk(0)) - 4096 - 32;
    return free > 0 ? free : 0;
}

// std::vector calls this. The version of the C++ library throws an exception,
// which this firmware does not use, and that code takes several KB of RAM.
namespace std {
[[noreturn]] void __throw_length_error(const char *text) { panic("%s", text); }
}
