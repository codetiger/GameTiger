#pragma once

#include "engine/common.h"
#include "engine/video.h"
#include "fatfs/ff.h"
#include "screens/cardgame.h"

struct SoundStream;

// Plays a video from the microSD card, while reading it. engine/video.h describes the
// format.
class VideoScreen : public CardGame
{
private:
    FIL *file; // Owned by this class
    VideoHeader header;
    enum {FILLING, PLAYING, PAUSED} state = FILLING;
    const char *errorText = NULL;

    // The next part of the file, starting with a packet. While paused, it holds the
    // pixels under the bar instead, and is read again afterwards.
    uint8_t *buffer = NULL;
    uint32_t capacity = 0, filled = 0;
    uint32_t bufferStart = 0; // Its position in the file

    SoundStream *stream = NULL;
    uint32_t nextPicture = 0; // The number of the next packet
    uint32_t nextTime = 0; // When to show it, in microseconds
    int32_t lateness = 0; // Of this frame
    bool isDue = false;
    bool isPausing = false; // Pauses after the next picture
    bool hasBar = false; // On the screen, with the time and the keys

    void fail(const char *text);
    void freeMemory();
    bool readFrom(uint32_t position);
    bool fillBuffer();
    const VideoPacket *getPacket() const;
    void restartSound();
    void planNext();
    void playPacket(Display *display);
    void pause();
    void seek(int seconds);
    void drawBar(Display *display);
    void removeBar(Display *display);

public:
    VideoScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint8_t option, FIL *file);
    ~VideoScreen();

    // Reads the header. False if this is not a video.
    static bool readHeader(FIL &file, VideoHeader &header);
    static bool isSupported(const VideoHeader &header);

    bool finishSave() override { return true; }
    bool isFullScreen() const override { return this->errorText == NULL; }
    void update(uint16_t deltaTimeMS) override;
    void draw(Display *display) override;
    void keyPressed(uint8_t key) override;
};
