#include "screens/videoscreen.h"

#include <stdio.h>
#include <string.h>
#include <algorithm>

#include "drivers/keyboard.h"
#include "drivers/sdcard.h"
#include "engine/sound.h"
#include "engine/theme.h"
#include "pico/time.h"

#define READ_SIZE (16 * 1024) // In each frame, which takes about 9 ms
#define MIN_READ_SIZE (4 * 1024) // Small parts take almost as long
#define MAX_BUFFER_SIZE (48 * 1024)
#define VIDEO_SPARE_MEMORY (4 * 1024)
// A picture is shown in the frame that is closest to its time
#define HALF_FRAME_US 8371
// The sound may be this many samples away from the pictures, about 18 ms. The driver
// takes 128 at once, so it is never exact.
#define MAX_SOUND_OFFSET 400
#define END_US 100000 // The last picture stays until the sound has ended
#define SEEK_SECONDS 10
#define BAR_TOP 194
#define BAR_SIZE ((DISPLAY_HEIGHT - BAR_TOP) * DISPLAY_WIDTH * sizeof(Color))

VideoScreen::VideoScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, FIL *file)
    : CardGame(VIDEOSCREEN, rcb, hscb, option), file(file) {
    if(!readHeader(*file, this->header)) {
        this->fail("Cannot read the SD card");
        return;
    }
    this->stream = new SoundStream();
    const uint32_t free = getFreeMemory();
    const uint32_t size = std::min<uint32_t>(free > VIDEO_SPARE_MEMORY ? free - VIDEO_SPARE_MEMORY : 0, MAX_BUFFER_SIZE);
    if(size < VIDEO_MAX_ROW_SIZE + std::max<uint32_t>(this->header.largestPacket + MIN_READ_SIZE + SD_SECTOR_SIZE, BAR_SIZE)) {
        this->fail("Not enough memory for this video");
        return;
    }
    // A damaged picture can make the decoder read one row too much
    this->capacity = (size - VIDEO_MAX_ROW_SIZE) & ~(SD_SECTOR_SIZE - 1);
    this->buffer = (uint8_t*)malloc(this->capacity + VIDEO_MAX_ROW_SIZE);
    printf("[VideoScreen] %lu pictures, buffer of %lu bytes\n", (unsigned long)this->header.pictureCount, (unsigned long)this->capacity);
    this->restartSound();
    this->readFrom(VIDEO_HEADER_SIZE);
}

VideoScreen::~VideoScreen() {
    this->freeMemory();
}

void VideoScreen::freeMemory() {
    setSoundStream(NULL);
    delete this->stream;
    this->stream = NULL;
    free(this->buffer);
    this->buffer = NULL;
    if(this->file != NULL)
        f_close(this->file);
    delete this->file;
    this->file = NULL;
}

// Shows the text instead of the video
void VideoScreen::fail(const char *text) {
    printf("[VideoScreen] %s\n", text);
    this->errorText = text;
    this->freeMemory();
}

bool VideoScreen::readHeader(FIL &file, VideoHeader &header) {
    UINT length;
    return f_lseek(&file, 0) == FR_OK && f_read(&file, &header, sizeof(header), &length) == FR_OK && length == sizeof(header) && header.magic == VIDEO_MAGIC;
}

bool VideoScreen::isSupported(const VideoHeader &header) {
    return header.version == VIDEO_VERSION && header.width == DISPLAY_WIDTH && header.height == DISPLAY_HEIGHT
        && header.sampleRate == SAMPLE_RATE && header.audioLead >= SoundStream::START && header.audioLead < SoundStream::SIZE
        && header.keyInterval > 0 && header.pictureCount > 0 && header.pictureTime >= 10000 && header.pictureTime <= 100000
        && header.largestPacket <= MAX_BUFFER_SIZE;
}

// Continues with the packet at this position. The file is always read in whole sectors,
// which go to the buffer directly.
bool VideoScreen::readFrom(uint32_t position) {
    const uint32_t skipped = position % SD_SECTOR_SIZE;
    UINT length;
    this->filled = 0;
    this->bufferStart = position;
    if(f_lseek(this->file, position - skipped) != FR_OK || f_read(this->file, this->buffer, SD_SECTOR_SIZE, &length) != FR_OK || length <= skipped) {
        this->fail("Cannot read the SD card");
        return false;
    }
    this->filled = length - skipped;
    memmove(this->buffer, this->buffer + skipped, this->filled);
    return true;
}

// Reads the next part. Returns true if nothing more fits, or if the file has ended.
bool VideoScreen::fillBuffer() {
    const uint32_t space = (this->capacity - this->filled) & ~(SD_SECTOR_SIZE - 1);
    if(space < MIN_READ_SIZE || f_eof(this->file))
        return true;
    UINT length;
    if(f_read(this->file, this->buffer + this->filled, std::min<uint32_t>(space, READ_SIZE), &length) != FR_OK) {
        this->fail("Cannot read the SD card");
        return false;
    }
    this->filled += length;
    return false;
}

// The next packet, or NULL if it is not complete yet
const VideoPacket *VideoScreen::getPacket() const {
    const VideoPacket *packet = (const VideoPacket*)this->buffer;
    return this->filled >= sizeof(VideoPacket) && this->filled >= packet->size ? packet : NULL;
}

// The samples of each packet are played after these
void VideoScreen::restartSound() {
    setSoundStream(NULL);
    static const int16_t silence[64] = {};
    this->stream->read = this->stream->written = 0;
    this->stream->isPlaying = false;
    for (int left = this->header.audioLead; left > 0; left -= 64)
        this->stream->write(silence, std::min(left, 64));
}

void VideoScreen::update(uint16_t deltaTimeMS) {
    if(this->errorText != NULL || this->state == PAUSED || this->hasBar)
        return;
    const uint32_t now = time_us_32(); // Before reading, as that takes a different time in each frame
    const bool isFull = this->fillBuffer();
    if(this->errorText != NULL)
        return;
    if(this->state == FILLING) {
        if(!isFull)
            return;
        this->state = PLAYING;
        this->nextTime = now;
        setSoundStream(this->stream);
    }
    this->lateness = now - this->nextTime;
    if(this->nextPicture == this->header.pictureCount) {
        if(this->lateness > END_US)
            this->returnCallBack(this->screenId, this->option);
        return;
    }
    this->isDue = this->lateness >= -HALF_FRAME_US && this->getPacket() != NULL;
    if(isFull && this->getPacket() == NULL)
        this->fail("This video is damaged");
}

// Sets the time of the picture after the one that is shown now. The sound sets the pace.
void VideoScreen::planNext() {
    const int rate = this->header.sampleRate;
    // Samples that are waiting too many, as if the picture was on time
    const int64_t offset = (int64_t)this->stream->getLevel() + (int64_t)this->lateness * rate / 1000000 - this->header.audioLead;
    if(offset > MAX_SOUND_OFFSET || offset < -MAX_SOUND_OFFSET)
        this->nextTime += (int32_t)(offset * 1000000 / rate);
    else if(this->lateness < HALF_FRAME_US)
        // Moves slowly to the middle between two changes of the frame, as the number of
        // frames for each picture would vary otherwise
        this->nextTime += this->lateness / 16;
    this->nextTime += this->header.pictureTime;
}

void VideoScreen::playPacket(Display *display) {
    const VideoPacket *packet = this->getPacket();
    const uint32_t size = packet->size, soundSize = packet->sampleCount * sizeof(int16_t);
    if(size % 4 != 0 || size > this->header.largestPacket || size < sizeof(VideoPacket) + soundSize) {
        this->fail("This video is damaged");
        return;
    }
    this->planNext();
    const int16_t *samples = (const int16_t*)(packet + 1);
    this->stream->write(samples, packet->sampleCount);

    const uint16_t *data = (const uint16_t*)(samples + packet->sampleCount), *end = (const uint16_t*)(this->buffer + size);
    for (int y = 0; y < DISPLAY_HEIGHT; y += VIDEO_BLOCK) {
        if(data < end) {
            display->getRow(y + VIDEO_BLOCK - 1); // Waits until these rows have been sent
            data = drawVideoRow(data, display->getRow(y));
        }
        if(data > end || (data == end && y + VIDEO_BLOCK < DISPLAY_HEIGHT)) {
            this->fail("This video is damaged");
            return;
        }
    }
    this->nextPicture++;
    this->filled -= size;
    this->bufferStart += size;
    memmove(this->buffer, this->buffer + size, this->filled);
}

// Continues with the last key picture before the new position
void VideoScreen::seek(int seconds) {
    const int target = (int)this->nextPicture + seconds * 1000000 / (int)this->header.pictureTime;
    const uint32_t key = std::max(std::min(target, (int)this->header.pictureCount - 1), 0) / this->header.keyInterval;
    uint32_t position;
    UINT length;
    if(f_lseek(this->file, this->header.indexStart + key * sizeof(position)) != FR_OK || f_read(this->file, &position, sizeof(position), &length) != FR_OK) {
        this->fail("Cannot read the SD card");
        return;
    }
    if(length != sizeof(position) || position < VIDEO_HEADER_SIZE || position >= this->header.indexStart || position % 4 != 0) {
        this->fail("This video is damaged");
        return;
    }
    // The key picture replaces the bar as well
    this->isPausing = this->state == PAUSED || (this->state == FILLING && this->isPausing);
    this->hasBar = false;
    this->isDue = false;
    this->state = FILLING;
    this->nextPicture = key * this->header.keyInterval;
    this->restartSound();
    this->readFrom(position);
}

static void drawTime(Display *display, uint32_t pictures, uint32_t pictureTime, int x, Align align) {
    const unsigned long seconds = (uint64_t)pictures * pictureTime / 1000000;
    char text[16];
    snprintf(text, sizeof(text), "%lu:%02lu", seconds / 60, seconds % 60);
    drawText(display, normalFont, text, x, BAR_TOP + 1, THEME_TEXT, align);
}

// The pictures only store changes, so what is under the bar has to come back later. There
// is no memory for it, except for the buffer.
void VideoScreen::drawBar(Display *display) {
    for (int y = BAR_TOP; y < DISPLAY_HEIGHT; y++)
        memcpy(this->buffer + (y - BAR_TOP) * DISPLAY_WIDTH * sizeof(Color), (const void*)display->getRow(y), DISPLAY_WIDTH * sizeof(Color));
    this->hasBar = true;

    display->fillRect(Rect2(0, BAR_TOP, DISPLAY_WIDTH, DISPLAY_HEIGHT - BAR_TOP), THEME_BACKGROUND);
    drawTime(display, this->nextPicture, this->header.pictureTime, 12, Align::LEFT);
    drawTime(display, this->header.pictureCount, this->header.pictureTime, DISPLAY_WIDTH - 12, Align::RIGHT);
    const int left = 70, width = DISPLAY_WIDTH - 2 * left;
    fillRoundRect(display, Rect2(left, BAR_TOP + 9, width, 8), 4, THEME_SELECTED);
    fillRoundRect(display, Rect2(left, BAR_TOP + 9, 8 + (uint64_t)(width - 8) * this->nextPicture / this->header.pictureCount, 8), 4, THEME_HIGHLIGHT);
    drawKeyHints(display, {{"A", "Play"}, {"B", "Back"}, {"Left / Right", "10 seconds"}});
}

void VideoScreen::removeBar(Display *display) {
    for (int y = BAR_TOP; y < DISPLAY_HEIGHT; y++)
        memcpy((void*)display->getRow(y), this->buffer + (y - BAR_TOP) * DISPLAY_WIDTH * sizeof(Color), DISPLAY_WIDTH * sizeof(Color));
    this->hasBar = false;
    this->readFrom(this->bufferStart);
}

void VideoScreen::draw(Display *display) {
    if(this->errorText == NULL && this->isDue) {
        this->isDue = false;
        this->playPacket(display);
        if(this->isPausing)
            this->pause();
    }
    if(this->errorText == NULL && this->state != PAUSED && this->hasBar)
        this->removeBar(display);
    if(this->errorText == NULL && this->state == PAUSED && !this->hasBar)
        this->drawBar(display);
    if(this->errorText != NULL) {
        drawTitle(display, "Videos");
        drawMessage(display, this->errorText);
        drawKeyHints(display, {{"B", "Back"}});
    }
}

void VideoScreen::pause() {
    setSoundStream(NULL);
    this->isPausing = false;
    this->isDue = false;
    this->state = PAUSED;
}

void VideoScreen::keyPressed(uint8_t key) {
    if(key == KEY_B || key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
    else if(this->errorText != NULL)
        return;
    else if(key == KEY_LEFT || key == KEY_RIGHT)
        this->seek(key == KEY_LEFT ? -SEEK_SECONDS : SEEK_SECONDS);
    else if(key == KEY_A || key == KEY_START) {
        if(this->state == PLAYING)
            this->pause();
        else if(this->state == PAUSED)
            this->state = FILLING; // Draws without the bar first
        else
            this->isPausing = !this->isPausing;
    }
}
