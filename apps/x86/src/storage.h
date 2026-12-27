#pragma once
#include <stddef.h>
#include <stdint.h>
#include "fatfs/ff.h"
#include "disk.h"

namespace x86 {
constexpr const char *kDiskDir = "/x86/disks";
constexpr const char *kTempDir = "/x86/tmp";

class Storage : public Disk {
public:
    bool mount();
    // Opens the image that was chosen in the firmware. The id is the CRC-32 of its path.
    bool openDisk(uint32_t id);
    // What the image is
    bool isCd() const { return isCd_; }
    bool isFloppy() const { return sectors_ <= 5760; } // Up to 2.88 MB
    // Of the open image, without the folder
    const char *diskName() const { return path_ + sizeof("/x86/disks/") - 1; }
    uint32_t sectors() const override { return sectors_; }
    bool read(uint32_t sector, uint8_t *data, uint32_t count) override;
    bool write(uint32_t sector, const uint8_t *data, uint32_t count) override;
    void closeDisk();
    // Writes everything that is still in the memory of the console
    bool sync();
    bool isChanged() const { return changed_; }
    uint32_t changes() const { return changes_; } // How many there were
    // Identifies the image and its last change. Only while it is closed.
    uint32_t stamp();
private:
    char path_[sizeof("/x86/disks/") + 256]{};
    FIL disk_{};
    bool diskOpen_ = false, changed_ = false;
    uint32_t changes_ = 0;
    DWORD clusters_[256]; // Where the parts of the image are
    uint32_t sectors_ = 0;
    bool isCd_ = false;
};
}
