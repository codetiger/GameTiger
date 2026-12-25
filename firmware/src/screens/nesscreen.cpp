#include "screens/nesscreen.h"

#include <stdio.h>
#include <stdlib.h>

#include "drivers/checksum.h"
#include "drivers/keyboard.h"
#include "engine/overlay.h"
#include "engine/sound.h"
#include "engine/theme.h"
#include "nes/nes.h"

// Hold Select this long to return to the menu
#define EXIT_HOLD_MS 1500

// Memory to leave for small allocations, such as the ones for saving
#define NES_SPARE_MEMORY (6 * 1024)

// The console shows 59.7 frames per second, but a NES has 60.1. So it runs a bit slower,
// and its sound has to fill the time of these frames.
#define FRAMES_PER_SECOND 59.73f
#define SOUND_STEP (int32_t)(NES_FRAME_CYCLES * FRAMES_PER_SECOND * NES_CYCLE / SAMPLE_RATE)
// Samples that wait to be played after each frame
#define SOUND_LEVEL 900

NesScreen::NesScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, const char *savePath)
    : CardGame(ScreenEnum::NESSCREEN, rcb, hscb, option), rom(rom), save(savePath) {
}

uint16_t *__not_in_flash_func(NesScreen::getLine)(void *user, int line) {
    static_assert(sizeof(Color) == sizeof(uint16_t));
    return &((NesScreen*)user)->display->getLine(line)->value;
}

void NesScreen::playSamples(void *user, const int16_t *samples, int count) {
    ((NesScreen*)user)->stream->write(samples, count);
}

// Starts the game. Its picture leaves only a part of the frame buffer unused, but the
// rest of the memory is enough.
void NesScreen::load(Display *display) {
    NesInfo info;
    if(!nesReadHeader(this->rom, info) || !nesIsSupported(info)) {
        this->fail("This game is not supported");
        return;
    }
    printf("[NesScreen] Type %d, %lu + %lu KB\n", info.mapper, (unsigned long)(info.prgSize / 1024), (unsigned long)(info.chrSize / 1024));
    const size_t needed = sizeof(Nes) + sizeof(SoundStream) + info.prgRamSize + info.chrRamSize;
    if(needed + NES_SPARE_MEMORY > getFreeMemory()) {
        this->fail("Not enough memory for this game");
        return;
    }
    this->display = display;
    size_t freeSize;
    display->startPicture(NES_PICTURE, &freeSize);
    LOAD_OVERLAY(nes);
    this->nes = new Nes();
    this->stream = new SoundStream();
    this->prgRam = (uint8_t*)calloc(info.prgRamSize, 1);
    if(info.chrRamSize > 0)
        this->chrRam = (uint8_t*)calloc(info.chrRamSize, 1);
    if(info.hasBattery) {
        const uint32_t gameId = fastCrc32(this->rom, info.prgStart + info.prgSize);
        if(!this->save.load(gameId, this->prgRam, info.prgRamSize, NULL)) {
            // Starting without the save would replace it
            this->fail("Cannot read the save of this game");
            return;
        }
    }
    this->nes->user = this;
    this->nes->getLine = getLine;
    this->nes->playSound = playSamples;
    this->nes->soundStep = SOUND_STEP;
    nesStart(*this->nes, this->rom, info, this->prgRam, this->chrRam);
    setSoundStream(this->stream);
}

// Shows the text instead of running the game
void NesScreen::fail(const char *text) {
    printf("[NesScreen] %s\n", text);
    this->errorText = text;
    this->freeMemory();
}

void NesScreen::freeMemory() {
    this->save.close();
    setSoundStream(NULL);
    delete this->stream;
    delete this->nes;
    free(this->prgRam);
    free(this->chrRam);
    this->stream = NULL;
    this->nes = NULL;
    this->prgRam = this->chrRam = NULL;
    if(this->display != NULL)
        this->display->endPicture();
    this->display = NULL;
}

bool NesScreen::finishSave() {
    const bool isChanged = this->nes != NULL && this->nes->prgRamChanged;
    if(isChanged)
        this->nes->prgRamChanged = false;
    return this->save.finish(isChanged);
}

NesScreen::~NesScreen() {
    if(!this->save.hasFailed())
        this->finishSave();
    this->freeMemory();
}

void NesScreen::update(uint16_t deltaTimeMS) {
    if(this->nes == NULL)
        return;
    if(this->buttons & NES_SELECT) {
        this->exitHoldTime += deltaTimeMS;
        if(this->exitHoldTime >= EXIT_HOLD_MS) {
            this->returnCallBack(this->screenId, this->option);
            return;
        }
    } else
        this->exitHoldTime = 0;

    // Two clocks are never the same. Making the samples slightly longer or shorter keeps
    // the same number of them waiting. Nobody can hear this.
    const int difference = (int)this->stream->getLevel() - SOUND_LEVEL;
    this->nes->soundStep = SOUND_STEP + difference / 4;
    this->nes->buttons = this->buttons;
    nesRunFrame(*this->nes);
    if(this->nes->isJammed) {
        // Its last changes may be wrong, so do not save them
        this->fail("The game has crashed");
        return;
    }
    this->save.update(this->nes->prgRamChanged, deltaTimeMS);
    this->nes->prgRamChanged = false;
}

void NesScreen::draw(Display *display) {
    if(this->nes == NULL && this->errorText == NULL)
        this->load(display);
    // The emulator draws the picture, so this only removes the old battery icon next to it
    display->clear(BLACKCOLOR);
    if(this->errorText != NULL) {
        drawTitle(display, "NES");
        drawMessage(display, this->errorText);
        drawKeyHints(display, {{"B", "Back"}});
    }
}

// Indexed by key id
static_assert(KEY_UP == 0 && KEY_DOWN == 1 && KEY_LEFT == 2 && KEY_RIGHT == 3 && KEY_A == 4 && KEY_B == 5 && KEY_START == 6 && KEY_SELECT == 7);
static const uint8_t buttonBits[KEY_COUNT] = {NES_UP, NES_DOWN, NES_LEFT, NES_RIGHT, NES_A, NES_B, NES_START, NES_SELECT};

void NesScreen::keyPressed(uint8_t key) {
    this->buttons |= buttonBits[key];
    if((key == KEY_SELECT || key == KEY_B) && this->errorText != NULL)
        this->returnCallBack(this->screenId, this->option);
}

void NesScreen::keyReleased(uint8_t key) {
    this->buttons &= ~buttonBits[key];
}
