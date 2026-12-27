#include "storage.h"
#include <cstring>
#include <cstdio>
#include "engine/crc32.h"
#include "engine/storage.h"

namespace x86 {
namespace {
bool emptyOrExists(const char *path) {
    FRESULT result = f_mkdir(path);
    return result == FR_OK || result == FR_EXIST;
}
}

bool Storage::mount() {
    return openStorage() == STORAGE_READY && emptyOrExists("/x86") &&
        emptyOrExists(kDiskDir) && emptyOrExists(kTempDir);
}

bool Storage::openDisk(uint32_t id) {
    closeDisk();
    // Too large for the stack
    static DIR directory;
    static FILINFO info;
    if (f_opendir(&directory, kDiskDir) != FR_OK) return false;
    bool found = false;
    while (!found && f_readdir(&directory, &info) == FR_OK && info.fname[0]) {
        std::snprintf(path_, sizeof(path_), "%s/%s", kDiskDir, info.fname);
        found = !(info.fattrib & AM_DIR) && crc32(reinterpret_cast<const uint8_t *>(path_), std::strlen(path_)) == id;
    }
    f_closedir(&directory);
    if (!found || f_open(&disk_, path_, FA_READ | FA_WRITE) != FR_OK) return false;
    diskOpen_ = true;
    const FSIZE_t size = f_size(&disk_);
    if (size < 512 || size % 512) { closeDisk(); return false; }
    sectors_ = static_cast<uint32_t>(size / 512);
    // Otherwise each seek reads the chain of clusters again. An image in too many parts
    // still works, but slower.
    clusters_[0] = sizeof(clusters_) / sizeof(clusters_[0]);
    disk_.cltbl = clusters_;
    if (f_lseek(&disk_, CREATE_LINKMAP) != FR_OK) disk_.cltbl = nullptr;
    // A CD has this in its sector 16, which has 2 KB
    uint8_t name[8] = {};
    UINT count = 0;
    isCd_ = f_lseek(&disk_, 0x8000) == FR_OK && f_read(&disk_, name, sizeof(name), &count) == FR_OK && std::memcmp(name + 1, "CD001", 5) == 0;
    return true;
}

bool Storage::read(uint32_t sector, uint8_t *data, uint32_t count) {
    UINT size = 0;
    return diskOpen_ && sector < sectors_ && count <= sectors_ - sector && f_lseek(&disk_, static_cast<FSIZE_t>(sector) * 512) == FR_OK &&
        f_read(&disk_, data, count * 512, &size) == FR_OK && size == count * 512;
}
bool Storage::write(uint32_t sector, const uint8_t *data, uint32_t count) {
    UINT size = 0;
    changed_ = true;
    ++changes_;
    return diskOpen_ && sector < sectors_ && count <= sectors_ - sector && f_lseek(&disk_, static_cast<FSIZE_t>(sector) * 512) == FR_OK &&
        f_write(&disk_, data, count * 512, &size) == FR_OK && size == count * 512;
}
bool Storage::sync() {
    changed_ = false;
    return f_sync(&disk_) == FR_OK;
}
uint32_t Storage::stamp() {
    static FILINFO info;
    if (f_stat(path_, &info) != FR_OK) return 0;
    const uint32_t parts[] = {crc32(reinterpret_cast<const uint8_t *>(path_), std::strlen(path_)), static_cast<uint32_t>(info.fsize), info.fdate, info.ftime};
    return crc32(reinterpret_cast<const uint8_t *>(parts), sizeof(parts));
}
void Storage::closeDisk() {
    if (diskOpen_) f_close(&disk_);
    diskOpen_ = false;
    sectors_ = 0;
}
}
