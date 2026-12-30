#include "screens/menuapps.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <memory>

#include "drivers/saveflash.h"
#include "engine/crc32.h"

static_assert(sizeof(AppHeader) == APP_HEADER_SIZE);

static RomCopy::Status checkHeader(const AppHeader &header, uint32_t &size) {
    if(header.magic != APP_MAGIC || header.size < 2 * APP_HEADER_SIZE)
        return RomCopy::NOT_A_GAME;
    size = header.size;
    return header.version == APP_VERSION && header.address == APP_ADDRESS ? RomCopy::COPYING : RomCopy::NOT_SUPPORTED;
}

static RomCopy::Status checkApp(FIL &file, uint32_t &size) {
    AppHeader header;
    UINT length;
    if(f_read(&file, &header, offsetof(AppHeader, name), &length) != FR_OK)
        return RomCopy::READ_ERROR;
    return length < offsetof(AppHeader, name) ? RomCopy::NOT_A_GAME : checkHeader(header, size);
}

static const char *const appFolders[] = {"/apps", "/", NULL};
static const char *const appExtensions[] = {".tiger", NULL};
const RomFormat appFormat = {appFolders, appExtensions, ".tiger.sav", checkApp, NULL};

// A .tiger file on the card, or in the flash
struct AppFile {
    FIL *file;
    const uint8_t *flash;
    uint32_t size;

    bool read(uint32_t start, void *data, UINT length) const {
        if(this->flash == NULL) {
            UINT done;
            return f_lseek(this->file, start) == FR_OK && f_read(this->file, data, length, &done) == FR_OK && done == length;
        }
        if(start > this->size || length > this->size - start)
            return false;
        memcpy(data, this->flash + start, length);
        return true;
    }
};

// The header and the entry on the menu, which the check of the format does not look at
static RomCopy::Status readInfo(MenuApp &app, const AppFile &file) {
    AppHeader header;
    if(!file.read(0, &header, sizeof(header)))
        return RomCopy::READ_ERROR;
    if(header.infoSize != sizeof(AppInfo))
        return RomCopy::NOT_A_GAME;
    if(file.size < header.size + sizeof(AppInfo))
        return RomCopy::INCOMPLETE;
    struct { uint32_t magic, accent; char text[APP_TEXT_SIZE]; } start;
    static_assert(sizeof(start) == offsetof(AppInfo, palette));
    static_assert(sizeof(app.palette) == sizeof(AppInfo::palette) && sizeof(app.alphas) == sizeof(AppInfo::alphas));
    if(!file.read(header.size, &start, sizeof(start)) || !file.read(header.size + offsetof(AppInfo, palette), app.palette, sizeof(app.palette)) ||
        !file.read(header.size + offsetof(AppInfo, alphas), app.alphas, sizeof(app.alphas)) || !file.read(header.size + offsetof(AppInfo, icon), app.icon, sizeof(app.icon)))
        return RomCopy::READ_ERROR;
    if(start.magic != APP_INFO_MAGIC)
        return RomCopy::NOT_A_GAME;
    app.infoStart = header.size;
    app.flashSize = header.size;
    app.accent = start.accent;
    snprintf(app.name, sizeof(app.name), "%.*s", (int)strnlen(header.name, sizeof(header.name)), header.name);
    snprintf(app.text, sizeof(app.text), "%.*s", (int)strnlen(start.text, sizeof(start.text)), start.text);
    return RomCopy::READY;
}

static void readApp(MenuApp &app) {
    // Until the file says more, its name and no icon
    snprintf(app.name, sizeof(app.name), "%.*s", (int)sizeof(app.name) - 1, app.file.title); // Cut off if it is longer
    snprintf(app.text, sizeof(app.text), "%s", app.file.details);
    app.accent = 0x4c5cb4;
    app.flash = NULL;
    uint32_t id = crc32((const uint8_t*)app.file.title, strlen(app.file.title));
    app.id = crc32((const uint8_t*)app.file.details, strlen(app.file.details), id);
    // Too large for the stack
    std::unique_ptr<FIL> file(new FIL);
    app.status = RomCopy::openFile(appFormat, app.file, *file);
    if(app.status != RomCopy::READY)
        return;
    app.status = readInfo(app, {file.get(), NULL, (uint32_t)f_size(file.get())});
    f_close(file.get());
}

// A file in the bundle, only in the free part of the firmware's area or behind the slot
static bool readBundled(MenuApp &app, const AppBundleEntry &entry, uint32_t slotEnd) {
    const bool isInFirmware = entry.address >= 0x10000000 && entry.address < APP_BUNDLE_ADDRESS && entry.size <= APP_BUNDLE_ADDRESS - entry.address;
    const bool isBehindSlot = entry.address >= slotEnd && entry.address < APP_SLOT_END && entry.size <= APP_SLOT_END - entry.address;
    if(!(isInFirmware || isBehindSlot) || entry.size < sizeof(AppHeader))
        return false;
    memset(&app.file, 0, sizeof(app.file));
    const AppHeader *header = (const AppHeader*)readFlash(entry.address);
    uint32_t size = 0;
    app.flash = readFlash(entry.address);
    app.status = checkHeader(*header, size) == RomCopy::COPYING ? readInfo(app, {NULL, app.flash, entry.size}) : RomCopy::NOT_SUPPORTED;
    if(app.status != RomCopy::READY)
        return false;
    // Not the same as for a file, so that a program on the card is copied again
    const uint32_t id[] = {entry.address, header->checksum};
    app.id = crc32((const uint8_t*)id, sizeof(id));
    return true;
}

MenuApp *findApps(int maxCount, int &count, bool hasCard) {
    const AppBundle &bundle = *readAppBundle();
    const uint32_t slotEnd = appSlotEnd(&bundle);
    const int bundled = bundle.magic == APP_BUNDLE_MAGIC ? std::min((int)bundle.count, std::min((int)APP_BUNDLE_MAX, maxCount)) : 0;
    const int onCard = hasCard ? std::min(listRoms(appFormat, NULL, 0), maxCount - bundled) : 0;
    count = 0;
    if(bundled + std::max(onCard, 0) <= 0)
        return NULL;
    MenuApp *apps = new MenuApp[bundled + std::max(onCard, 0)];
    for (int i = 0; i < bundled; i++)
        if(readBundled(apps[count], bundle.apps[i], slotEnd))
            count++;
    if(onCard > 0) {
        std::unique_ptr<RomEntry[]> entries(new RomEntry[onCard]);
        const int found = std::min(listRoms(appFormat, entries.get(), onCard), onCard);
        const int fromFirmware = count;
        for (int i = 0; i < found; i++) {
            MenuApp &app = apps[count];
            app.file = entries[i];
            readApp(app);
            int same = -1;
            for (int j = 0; j < fromFirmware && app.status == RomCopy::READY; j++)
                if(apps[j].flash != NULL && strcmp(apps[j].name, app.name) == 0)
                    same = j;
            if(same >= 0)
                apps[same] = app;
            else
                count++;
        }
    }
    if(count == 0) {
        delete[] apps;
        return NULL;
    }
    return apps;
}

bool readLargeIcon(const MenuApp &app, uint8_t *pixels) {
    if(app.status != RomCopy::READY)
        return false;
    if(app.flash != NULL) {
        memcpy(pixels, app.flash + app.infoStart + offsetof(AppInfo, largeIcon), APP_LARGE_ICON_SIZE * APP_LARGE_ICON_SIZE);
        return true;
    }
    std::unique_ptr<FIL> file(new FIL);
    if(RomCopy::openFile(appFormat, app.file, *file) != RomCopy::READY)
        return false;
    const bool isRead = AppFile{file.get(), NULL, (uint32_t)f_size(file.get())}.read(app.infoStart + offsetof(AppInfo, largeIcon), pixels, APP_LARGE_ICON_SIZE * APP_LARGE_ICON_SIZE);
    f_close(file.get());
    return isRead;
}
