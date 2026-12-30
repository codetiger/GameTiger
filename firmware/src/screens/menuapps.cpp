#include "screens/menuapps.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <memory>

#include "engine/crc32.h"

static_assert(sizeof(AppHeader) == APP_HEADER_SIZE);

static RomCopy::Status checkApp(FIL &file, uint32_t &size) {
    AppHeader header;
    UINT length;
    if(f_read(&file, &header, offsetof(AppHeader, name), &length) != FR_OK)
        return RomCopy::READ_ERROR;
    if(length < offsetof(AppHeader, name) || header.magic != APP_MAGIC || header.size < 2 * APP_HEADER_SIZE)
        return RomCopy::NOT_A_GAME;
    size = header.size;
    return header.version == APP_VERSION && header.address == APP_ADDRESS ? RomCopy::COPYING : RomCopy::NOT_SUPPORTED;
}

static const char *const appFolders[] = {"/apps", "/", NULL};
static const char *const appExtensions[] = {".tiger", NULL};
const RomFormat appFormat = {appFolders, appExtensions, ".tiger.sav", checkApp, NULL};

static bool readPart(FIL &file, uint32_t start, void *data, UINT size) {
    UINT length;
    return f_lseek(&file, start) == FR_OK && f_read(&file, data, size, &length) == FR_OK && length == size;
}

// The header and the entry on the menu, which the check of the format does not look at
static RomCopy::Status readInfo(MenuApp &app, FIL &file) {
    AppHeader header;
    if(!readPart(file, 0, &header, sizeof(header)))
        return RomCopy::READ_ERROR;
    if(header.infoSize != sizeof(AppInfo))
        return RomCopy::NOT_A_GAME;
    if(f_size(&file) < (FSIZE_t)header.size + sizeof(AppInfo))
        return RomCopy::INCOMPLETE;
    struct { uint32_t magic, accent; char text[APP_TEXT_SIZE]; } start;
    static_assert(sizeof(start) == offsetof(AppInfo, palette));
    static_assert(sizeof(app.palette) == sizeof(AppInfo::palette) && sizeof(app.alphas) == sizeof(AppInfo::alphas));
    if(!readPart(file, header.size, &start, sizeof(start)) || !readPart(file, header.size + offsetof(AppInfo, palette), app.palette, sizeof(app.palette)) ||
        !readPart(file, header.size + offsetof(AppInfo, alphas), app.alphas, sizeof(app.alphas)) || !readPart(file, header.size + offsetof(AppInfo, icon), app.icon, sizeof(app.icon)))
        return RomCopy::READ_ERROR;
    if(start.magic != APP_INFO_MAGIC)
        return RomCopy::NOT_A_GAME;
    app.infoStart = header.size;
    app.accent = start.accent;
    snprintf(app.name, sizeof(app.name), "%.*s", (int)strnlen(header.name, sizeof(header.name)), header.name);
    snprintf(app.text, sizeof(app.text), "%.*s", (int)strnlen(start.text, sizeof(start.text)), start.text);
    return RomCopy::READY;
}

static void readApp(MenuApp &app) {
    // Until the file says more, its name and no icon
    snprintf(app.name, sizeof(app.name), "%s", app.file.title);
    snprintf(app.text, sizeof(app.text), "%s", app.file.details);
    app.accent = 0x4c5cb4;
    uint32_t id = crc32((const uint8_t*)app.file.title, strlen(app.file.title));
    app.id = crc32((const uint8_t*)app.file.details, strlen(app.file.details), id);
    // Too large for the stack
    std::unique_ptr<FIL> file(new FIL);
    app.status = RomCopy::openFile(appFormat, app.file, *file);
    if(app.status != RomCopy::READY)
        return;
    app.status = readInfo(app, *file);
    f_close(file.get());
}

MenuApp *findApps(int maxCount, int &count) {
    count = std::min(listRoms(appFormat, NULL, 0), maxCount);
    if(count <= 0)
        return NULL;
    std::unique_ptr<RomEntry[]> entries(new RomEntry[count]);
    count = std::min(listRoms(appFormat, entries.get(), count), count);
    MenuApp *apps = new MenuApp[count];
    for (int i = 0; i < count; i++) {
        apps[i].file = entries[i];
        readApp(apps[i]);
    }
    return apps;
}

bool readLargeIcon(const MenuApp &app, uint8_t *pixels) {
    if(app.status != RomCopy::READY)
        return false;
    std::unique_ptr<FIL> file(new FIL);
    if(RomCopy::openFile(appFormat, app.file, *file) != RomCopy::READY)
        return false;
    const bool isRead = readPart(*file, app.infoStart + offsetof(AppInfo, largeIcon), pixels, APP_LARGE_ICON_SIZE * APP_LARGE_ICON_SIZE);
    f_close(file.get());
    return isRead;
}
