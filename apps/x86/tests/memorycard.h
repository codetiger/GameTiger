#pragma once
// Replaces FatFs with one file in the memory
#include <cstring>
#include <vector>
#include "fatfs/ff.h"
#include "../src/ram.h"

inline std::vector<uint8_t> cardFile;
inline bool cardFileExists = false, cardFails = false;
inline size_t cardPosition = 0;

extern "C" {
inline FRESULT f_open(FIL *file, const TCHAR *, BYTE mode) {
    if (mode & FA_CREATE_ALWAYS) { cardFile.clear(); cardFileExists = true; }
    if (!cardFileExists) return FR_NO_FILE;
    file->obj.objsize = cardFile.size();
    cardPosition = 0;
    return FR_OK;
}
inline FRESULT f_stat(const TCHAR *, FILINFO *info) {
    info->fsize = cardFile.size();
    return cardFileExists ? FR_OK : FR_NO_FILE;
}
inline FRESULT f_close(FIL *) { return FR_OK; }
inline FRESULT f_sync(FIL *) { return FR_OK; }
inline FRESULT f_lseek(FIL *file, FSIZE_t position) {
    if (cardFails) return FR_DISK_ERR;
    if (position > cardFile.size()) cardFile.resize(position, 0xcc); // Makes the file larger, with anything in it
    file->obj.objsize = cardFile.size();
    cardPosition = position;
    return FR_OK;
}
inline FRESULT f_read(FIL *, void *data, UINT size, UINT *count) {
    *count = cardPosition >= cardFile.size() ? 0 : size < cardFile.size() - cardPosition ? size : cardFile.size() - cardPosition;
    if (*count) std::memcpy(data, cardFile.data() + cardPosition, *count);
    cardPosition += *count;
    return FR_OK;
}
inline FRESULT f_write(FIL *file, const void *data, UINT size, UINT *count) {
    if (cardFails) return FR_DISK_ERR;
    if (cardPosition + size > cardFile.size()) cardFile.resize(cardPosition + size);
    std::memcpy(cardFile.data() + cardPosition, data, size);
    cardPosition += size;
    file->obj.objsize = cardFile.size();
    *count = size;
    return FR_OK;
}
}

// Behaves like flash: erasing sets all bits, and writing can only clear them
struct MemoryFlash : x86::SpareFlash {
    std::vector<uint8_t> data = std::vector<uint8_t>(kBlockPages * 1024 * 64);
    uint32_t count = 64, erased = 0;
    uint32_t blocks() const override { return count; }
    void erase(uint32_t block) override { std::memset(&data[block * kBlockPages * 1024], 0xff, kBlockPages * 1024); ++erased; }
    bool write(uint32_t page, const uint8_t *source) override {
        for (int i = 0; i < 1024; ++i) data[page * 1024 + i] &= source[i];
        return std::memcmp(&data[page * 1024], source, 1024) == 0;
    }
    const uint8_t *read(uint32_t page) const override { return &data[page * 1024]; }
};
