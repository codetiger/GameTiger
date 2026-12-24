#pragma once

// The tests have no interrupts
struct AudioLock {
    AudioLock() {}
    ~AudioLock() {}
};
