#include "screens/cardgame.h"
#include "screens/videoscreen.h"

// Videos play from the card, as they are too large for the flash

static RomCopy::Status checkVideo(FIL &file, uint32_t &size) {
    VideoHeader header;
    if(!VideoScreen::readHeader(file, header))
        return f_error(&file) ? RomCopy::READ_ERROR : RomCopy::NOT_A_GAME;
    if(!VideoScreen::isSupported(header))
        return RomCopy::NOT_SUPPORTED;
    // The index is at the end
    const uint32_t keys = (header.pictureCount + header.keyInterval - 1) / header.keyInterval;
    size = header.indexStart + keys * sizeof(uint32_t);
    return RomCopy::COPYING;
}

static CardGame *createVideo(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, FIL *file) {
    return new VideoScreen(rcb, hscb, option, file);
}

static const char *const videoFolders[] = {"/videos", "/", NULL};
static const char *const videoExtensions[] = {".gtv", NULL};
static const RomFormat videoFormat = {videoFolders, videoExtensions, "", checkVideo, NULL};

const CardGameKind videoFiles = {VIDEOSCREEN, "Videos", false, &videoFormat, "No videos in the folder videos", "This is not a GameTiger video", "This video needs another firmware", NULL, createVideo};
