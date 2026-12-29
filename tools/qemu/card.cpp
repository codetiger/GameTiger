// Makes images of microSD cards and copies files to them, with the file system of the firmware.
// Used by card.py. Usage: card new image sectors | add image file path-on-card | get image path-on-card file | list image
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include "fatfs/ff.h"
#include "fatfs/diskio.h"

static FILE *image;

extern "C" {
DSTATUS disk_initialize(BYTE) { return image ? 0 : STA_NOINIT; }
DSTATUS disk_status(BYTE) { return image ? 0 : STA_NOINIT; }
DRESULT disk_read(BYTE, BYTE *data, LBA_t sector, UINT count) {
    return fseeko(image, (off_t)sector * 512, SEEK_SET) == 0 && fread(data, 512, count, image) == count ? RES_OK : RES_ERROR;
}
DRESULT disk_write(BYTE, const BYTE *data, LBA_t sector, UINT count) {
    return fseeko(image, (off_t)sector * 512, SEEK_SET) == 0 && fwrite(data, 512, count, image) == count ? RES_OK : RES_ERROR;
}
DRESULT disk_ioctl(BYTE, BYTE command, void *data) {
    if(command == GET_SECTOR_COUNT) {
        fseeko(image, 0, SEEK_END);
        *(LBA_t*)data = ftello(image) / 512;
    } else if(command == GET_BLOCK_SIZE)
        *(DWORD*)data = 1;
    else if(command == CTRL_SYNC)
        return fflush(image) == 0 ? RES_OK : RES_ERROR;
    return RES_OK;
}
}

static void check(bool isFine, const char *what) {
    if(isFine)
        return;
    fprintf(stderr, "Failed: %s\n", what);
    exit(1);
}

static void list(const std::string &folder) {
    DIR directory;
    FILINFO info;
    check(f_opendir(&directory, folder.c_str()) == FR_OK, folder.c_str());
    while(f_readdir(&directory, &info) == FR_OK && info.fname[0]) {
        const std::string path = folder + "/" + info.fname;
        if(info.fattrib & AM_DIR)
            list(path);
        else
            printf("%10lu  %s\n", (unsigned long)info.fsize, path.c_str() + 1);
    }
    f_closedir(&directory);
}

// Copies in one of the directions
static void copy(const char *file, const std::string &path, bool toCard) {
    FILE *outside = fopen(file, toCard ? "rb" : "wb");
    check(outside, file);
    if(toCard)
        for (size_t end = path.find('/', 1); end != std::string::npos; end = path.find('/', end + 1)) {
            const FRESULT result = f_mkdir(path.substr(0, end).c_str());
            check(result == FR_OK || result == FR_EXIST, path.c_str());
        }
    FIL inside;
    check(f_open(&inside, path.c_str(), toCard ? FA_WRITE | FA_CREATE_ALWAYS : FA_READ) == FR_OK, path.c_str());
    std::vector<uint8_t> buffer(1 << 20);
    while(true) {
        UINT count = 0, written = 0;
        if(toCard) {
            count = fread(buffer.data(), 1, buffer.size(), outside);
            check(!ferror(outside), file);
            check(f_write(&inside, buffer.data(), count, &written) == FR_OK && written == count, "The card is full");
        } else {
            check(f_read(&inside, buffer.data(), buffer.size(), &count) == FR_OK, path.c_str());
            check(fwrite(buffer.data(), 1, count, outside) == count, file);
        }
        if(count == 0)
            break;
    }
    check(f_close(&inside) == FR_OK && fclose(outside) == 0, path.c_str());
}

int main(int argc, char **argv) {
    check(argc >= 3, "See the start of card.cpp");
    const std::string command = argv[1];
    static FATFS fileSystem;
    image = fopen(argv[2], command == "new" ? "wbx" : command == "add" ? "r+b" : "rb");
    check(image, argv[2]);
    if(command == "new") {
        // Only the parts that are written take space on the disk
        const off_t size = (off_t)atoll(argv[3]) * 512;
        check(fseeko(image, size - 1, SEEK_SET) == 0 && fputc(0, image) == 0, argv[2]);
        const MKFS_PARM format = {FM_FAT32, 0, 0, 0, 0};
        static BYTE work[1 << 16];
        check(f_mkfs("", &format, work, sizeof(work)) == FR_OK, "Creating the file system");
    } else {
        check(f_mount(&fileSystem, "", 1) == FR_OK, "The image has no FAT32 file system");
        if(command == "list")
            list("");
        else if(command == "add" && argc == 5)
            copy(argv[3], argv[4], true);
        else if(command == "get" && argc == 5)
            copy(argv[4], argv[3], false);
        else
            check(false, "See the start of card.cpp");
    }
    check(fclose(image) == 0, argv[2]);
}
