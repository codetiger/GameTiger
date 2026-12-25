#pragma once

// Keeps the thread for the sound away while it exists, like the one of the console
// does with its interrupt
struct AudioLock {
    AudioLock();
    ~AudioLock();
};
