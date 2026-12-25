// Runs a game in Python in a window on a computer, with the same code as the console
// for everything except for the hardware. See docs/python_api.md.

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "drivers/audio.h"
#include "drivers/display.h"
#include "drivers/keyboard.h"
#include "engine/cardsave.h"
#include "engine/gamesave.h"
#include "engine/sound.h"
#include "engine/storage.h"
#include "screens/pythonscreen.h"

#define FRAME_MS 16

static SDL_AudioDeviceID audio;
static bool hasLeft;
static bool isPicture; // Without a window, and with a time that does not depend on the computer
static uint32_t pictureTime;

// What the console has in its drivers

timetype getTime() { return isPicture ? pictureTime : SDL_GetTicks(); }
uint16_t getTimeDiffMS(timetype start) { return getTime() - start; }
size_t getFreeMemory() { return 1024 * 1024; }

AudioLock::AudioLock() {
    if(audio != 0)
        SDL_LockAudioDevice(audio);
}
AudioLock::~AudioLock() {
    if(audio != 0)
        SDL_UnlockAudioDevice(audio);
}

static const SDL_Scancode keys[KEY_COUNT][2] = {
    {SDL_SCANCODE_UP, SDL_SCANCODE_W}, {SDL_SCANCODE_DOWN, SDL_SCANCODE_S}, {SDL_SCANCODE_LEFT, SDL_SCANCODE_A}, {SDL_SCANCODE_RIGHT, SDL_SCANCODE_D},
    {SDL_SCANCODE_X, SDL_SCANCODE_SPACE}, {SDL_SCANCODE_Z, SDL_SCANCODE_C}, {SDL_SCANCODE_RETURN, SDL_SCANCODE_P}, {SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_ESCAPE},
};

bool isKeyDown(uint8_t key) {
    if(isPicture)
        return false;
    SDL_PumpEvents(); // A script that hangs also asks for it
    const uint8_t *state = SDL_GetKeyboardState(NULL);
    return state[keys[key][0]] || state[keys[key][1]];
}

// The saves are files next to the script, without the safety against power cuts

StorageStatus openStorage() { return STORAGE_READY; }
bool finishCardSave() { return true; }

CardSaveResult loadCardSave(const char *path, uint8_t *data, uint32_t size, uint8_t *clock) {
    FILE *file = fopen(path, "rb");
    if(file == NULL)
        return CARD_SAVE_NONE;
    const size_t length = fread(data, 1, size, file);
    fclose(file);
    return length > 0 ? CARD_SAVE_LOADED : CARD_SAVE_NONE;
}

bool storeCardSave(const char *path, const uint8_t *data, uint32_t size, const uint8_t *clock) {
    if(isPicture)
        return true;
    FILE *file = fopen(path, "wb");
    if(file == NULL)
        return false;
    const bool ok = fwrite(data, 1, size, file) == size;
    return fclose(file) == 0 && ok;
}

// Only for built-in games
bool loadGameSave(uint32_t, uint8_t *, uint32_t, uint8_t *) { return false; }
bool storeGameSave(uint32_t, const uint8_t *, uint32_t, const uint8_t *) { return false; }

static void onAudio(void *, uint8_t *data, int size) {
    mixSound((int16_t*)data, size / 2);
}

static void onLeft(int8_t, uint8_t) { hasLeft = true; }

// The script

static time_t getChangeTime(const char *path) {
    struct stat info;
    return stat(path, &info) == 0 ? info.st_mtime : 0;
}

static std::string getPicturesPath(const char *script) {
    const std::string path(script);
    return path.substr(0, path.rfind('.')) + ".pic";
}

struct Script {
    std::vector<uint8_t> source;
    std::unique_ptr<PythonScreen> screen;

    void read(FILE *file) {
        uint8_t buffer[4096];
        for (size_t length; (length = fread(buffer, 1, sizeof(buffer), file)) > 0;)
            this->source.insert(this->source.end(), buffer, buffer + length);
        fclose(file);
    }

    bool start(const char *name, int level) {
        FILE *file = fopen(name, "rb");
        if(file == NULL)
            return false;
        this->screen.reset();
        this->source.clear();
        this->read(file);
        // The pictures that belong to it. A game with both in one file has them already.
        file = fopen(getPicturesPath(name).c_str(), "rb");
        if(file != NULL && memchr(this->source.data(), 0, this->source.size()) == NULL) {
            this->source.resize((this->source.size() + 4) & ~3);
            this->read(file);
        } else if(file != NULL)
            fclose(file);
        hasLeft = false;
        this->screen.reset(new PythonScreen(onLeft, NULL, level, this->source.data(), this->source.size(), (std::string(name) + ".sav").c_str()));
        return true;
    }
};

static Display display;

static void getPixels(uint32_t *pixels) {
    for (int y = 0; y < DISPLAY_HEIGHT; y++) {
        const Color *row = display.getRow(y);
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            // The lowest bits repeat the highest ones, so that white is really white
            const uint32_t red = row[x].Colors.red, green = row[x].Colors.green, blue = row[x].Colors.blue;
            *pixels++ = 0xff000000 | (red << 3 | red >> 2) << 16 | (green << 2 | green >> 4) << 8 | (blue << 3 | blue >> 2);
        }
    }
}

// Plays without any keys, and writes the pixels of all pictures as red, green and blue
static bool record(Script &script, const std::string &path, int from, int to, int fps) {
    FILE *file = fopen(path.c_str(), "wb");
    if(file == NULL)
        return false;
    script.screen->keyPressed(KEY_A);
    script.screen->keyReleased(KEY_A);
    std::vector<uint32_t> pixels(DISPLAY_WIDTH * DISPLAY_HEIGHT);
    std::vector<uint8_t> bytes(pixels.size() * 3);
    bool ok = true;
    for (int i = 1; ok && pictureTime < (uint32_t)to; i++) {
        const uint32_t next = i * 1000 / fps;
        while(pictureTime < next) {
            const int step = std::min<int>(FRAME_MS, next - pictureTime);
            script.screen->update(step);
            script.screen->draw(&display);
            pictureTime += step;
        }
        if(next <= (uint32_t)from)
            continue;
        getPixels(pixels.data());
        for (size_t j = 0; j < pixels.size(); j++)
            for (int k = 0; k < 3; k++)
                bytes[j * 3 + k] = pixels[j] >> (16 - 8 * k);
        ok = fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    }
    return fclose(file) == 0 && ok;
}

static bool savePicture(Script &script, const std::string &path, float seconds) {
    // Starts games that wait for it
    script.screen->keyPressed(KEY_A);
    script.screen->keyReleased(KEY_A);
    script.screen->draw(&display);
    for (; pictureTime < seconds * 1000; pictureTime += FRAME_MS) {
        script.screen->update(FRAME_MS);
        script.screen->draw(&display);
    }
    std::vector<uint32_t> pixels(DISPLAY_WIDTH * DISPLAY_HEIGHT);
    getPixels(pixels.data());
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(), DISPLAY_WIDTH, DISPLAY_HEIGHT, 32, DISPLAY_WIDTH * 4, SDL_PIXELFORMAT_ARGB8888);
    const bool ok = surface != NULL && SDL_SaveBMP(surface, path.c_str()) == 0;
    SDL_FreeSurface(surface);
    return ok;
}

static int play(Script &script, const char *name, int level) {
    if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "Cannot open a window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *window = SDL_CreateWindow((std::string("GameTiger - ") + name).c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        DISPLAY_WIDTH * 3, DISPLAY_HEIGHT * 3, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, 0);
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    if(window == NULL || renderer == NULL || texture == NULL) {
        fprintf(stderr, "Cannot open a window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_RenderSetLogicalSize(renderer, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    SDL_AudioSpec format = {};
    format.freq = SAMPLE_RATE;
    format.format = AUDIO_S16SYS;
    format.channels = 1;
    format.samples = 512;
    format.callback = onAudio;
    audio = SDL_OpenAudioDevice(NULL, 0, &format, NULL, 0);
    if(audio == 0)
        fprintf(stderr, "No sound: %s\n", SDL_GetError());
    else
        SDL_PauseAudioDevice(audio, 0);

    std::vector<uint32_t> pixels(DISPLAY_WIDTH * DISPLAY_HEIGHT);
    bool wasDown[KEY_COUNT] = {};
    timetype lastFrame = getTime(), lastRepeat = lastFrame, lastCheck = lastFrame;
    auto getNewest = [&] { return std::max(getChangeTime(name), getChangeTime(getPicturesPath(name).c_str())); };
    time_t changed = getNewest();
    for (bool isOpen = true; isOpen;) {
        SDL_Event event;
        while(SDL_PollEvent(&event))
            if(event.type == SDL_QUIT)
                isOpen = false;
        // As in drivers/keyboard.cpp
        const bool repeat = getTimeDiffMS(lastRepeat) >= KEY_REPEAT_MS;
        if(repeat)
            lastRepeat = getTime();
        for (int i = 0; i < KEY_COUNT; i++) {
            const bool isDown = isKeyDown(i);
            if(isDown && !wasDown[i])
                script.screen->keyPressed(i);
            else if(!isDown && wasDown[i])
                script.screen->keyReleased(i);
            else if(isDown && repeat)
                script.screen->keyDown(i);
            wasDown[i] = isDown;
        }
        const uint16_t time = getTimeDiffMS(lastFrame);
        lastFrame = getTime();
        script.screen->update(time);
        script.screen->draw(&display);
        if(hasLeft)
            isOpen = false;
        if(getTimeDiffMS(lastCheck) >= 500) {
            lastCheck = getTime();
            const time_t now = getNewest();
            if(getChangeTime(name) != 0 && now != changed) {
                changed = now;
                printf("The script has changed\n");
                script.screen->finishSave();
                script.start(name, level);
            }
        }

        getPixels(pixels.data());
        SDL_UpdateTexture(texture, NULL, pixels.data(), DISPLAY_WIDTH * 4);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        SDL_RenderPresent(renderer);
        const uint32_t used = getTimeDiffMS(lastFrame);
        if(used < FRAME_MS)
            SDL_Delay(FRAME_MS - used);
    }
    script.screen->finishSave();
    if(audio != 0)
        SDL_CloseAudioDevice(audio);
    audio = 0;
    script.screen.reset();
    SDL_Quit();
    return 0;
}

int main(int argc, char **argv) {
    int level = 1;
    float seconds = 0;
    int from = 0, to = 0, fps = 0; // Of a recording, the first two in ms
    unsigned seed = time(NULL);
    std::string path, picture;
    for (int i = 1; i < argc; i++) {
        if(strcmp(argv[i], "--level") == 0 && i + 1 < argc)
            level = atoi(argv[++i]);
        else if(strcmp(argv[i], "--picture") == 0 && i + 2 < argc) {
            picture = argv[++i];
            seconds = atof(argv[++i]);
        } else if(strcmp(argv[i], "--record") == 0 && i + 4 < argc) {
            picture = argv[++i];
            from = atof(argv[++i]) * 1000;
            to = atof(argv[++i]) * 1000;
            fps = std::max(atoi(argv[++i]), 1);
        } else if(strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
            seed = atoi(argv[++i]);
        else if(argv[i][0] != '-' && path.empty())
            path = argv[i];
        else
            path = "", i = argc;
    }
    if(path.empty() || level < 1 || level > 6) {
        fprintf(stderr, "Usage: simulator game.py [--level 1 to 6] [--picture file.bmp seconds]\n"
            "    [--record file.raw from to fps] [--seed number]\n"
            "With --picture, plays without a window and any keys, and saves the screen after this time.\n"
            "With --record, saves all pictures between two times. tools/record.py makes a GIF from them.\n");
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0); // Shows what the script prints right away
    srand(seed);
    isPicture = !picture.empty();
    if(isPicture && picture[0] != '/') {
        std::unique_ptr<char, void (*)(void*)> folder(getcwd(NULL, 0), free);
        picture = std::string(folder.get()) + "/" + picture;
    }
    // A short path is enough from the folder of the script
    const size_t slash = path.rfind('/');
    if(slash != std::string::npos && chdir(path.substr(0, slash + 1).c_str()) != 0)
        path = "";
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    Script script;
    if(path.empty() || !script.start(name.c_str(), level)) {
        fprintf(stderr, "Cannot read the script\n");
        return 1;
    }
    if(!isPicture)
        return play(script, name.c_str(), level);
    if(fps > 0 ? !record(script, picture, from, to, fps) : !savePicture(script, picture, seconds)) {
        fprintf(stderr, "Cannot write the picture\n");
        return 1;
    }
    return 0;
}
